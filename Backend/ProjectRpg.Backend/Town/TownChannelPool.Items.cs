using System.Security.Cryptography;
using System.Text.Json;
using ProjectRpg.Backend.Api;
using ProjectRpg.Backend.Application;
using ProjectRpg.Backend.Contracts;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

namespace ProjectRpg.Backend.Town;

internal sealed partial class TownChannelPool
{
    private readonly ItemTransactionService transactions;
    private readonly IItemRepository itemRepository;
    private readonly TimeProvider clock;

    private sealed record Submission(Worker Worker, Guid Character, Reservation Seat);
    private sealed record InventoryReply(string Body, byte[]? Snapshot = null);

    // Don't hold the channel heartbeat or the pool lock across a database call.
    private async Task PollItemsAsync(CancellationToken ct)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(100));
        var parallel = new ParallelOptions { MaxDegreeOfParallelism = 8, CancellationToken = ct };
        while (await timer.WaitForNextTickAsync(ct))
        {
            List<Submission> batch = [];
            lock (gate)
            {
                foreach (var worker in workers)
                {
                    if (!worker.Ready || worker.Closing != null || worker.Tickets.Count == 0) continue;
                    try
                    {
                        var requests = Directory.EnumerateFiles(worker.Directory, "*.items")
                            .Select(path => Path.GetFileNameWithoutExtension(path)).ToHashSet(StringComparer.Ordinal);
                        foreach (var (character, seat) in worker.Tickets)
                            if (seat.PendingReply != null || (requests.Count > 0 && requests.Contains(seat.Ticket.ToString("N"))))
                                batch.Add(new(worker, character, seat));
                    }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException)
                    {
                        log.LogWarning("Could not check town inventory on port {Port}", worker.Port);
                    }
                }
            }
            if (batch.Count != 0) await Parallel.ForEachAsync(batch, parallel, ProcessItemsAsync);
        }
    }

    private bool IsCurrent(Submission message) => !stopping && workers.Contains(message.Worker)
        && message.Worker.Closing == null && !message.Worker.Process.HasExited
        && ReferenceEquals(message.Worker.Tickets.GetValueOrDefault(message.Character), message.Seat)
        && File.Exists(Seat(message.Worker, message.Seat.Ticket, "active"));

    private async ValueTask ProcessItemsAsync(Submission message, CancellationToken ct)
    {
        var (worker, character, seat) = message;
        string active = Seat(worker, seat.Ticket, "active");
        string input = Seat(worker, seat.Ticket, "items");
        string output = Seat(worker, seat.Ticket, "receipt");
        try
        {
            using var lease = await TownEndpoints.EnterCharacterAsync(character, ct);
            lock (gate)
            {
                if (!IsCurrent(message) || File.Exists(output)) return;
                if (seat.PendingReply != null)
                {
                    Deliver();
                    return;
                }
            }

            var request = ReadCommand(input, character);
            var arrival = ReadArrival(active, seat);
            InventoryReply reply = new("invalid");
            if (request != null && arrival != null)
            {
                // A published handoff may briefly have a live source and destination.
                // Neither can write during that overlap.
                bool exclusive;
                lock (gate)
                {
                    if (!IsCurrent(message)) return;
                    exclusive = !File.Exists(Seat(worker, seat.Ticket, "travel"))
                        && !worker.Transfers.ContainsKey(seat.Ticket)
                        && !workers.Any(w => w != worker && w.Tickets.TryGetValue(character, out var other)
                            && (File.Exists(Seat(w, other.Ticket, "active")) || File.Exists(Seat(w, other.Ticket, "pending"))));
                }
                reply = exclusive ? await CommitItemsAsync(request, arrival, ct)
                                  : Failure(request, ItemRepositoryCommitStatus.ValidationFailed);
            }

            lock (gate)
            {
                if (!IsCurrent(message)) return; // Next admission reads the durable result.
                if (reply.Snapshot != null)
                {
                    string path = Seat(worker, seat.Ticket, "snapshot");
                    File.WriteAllBytes(path + ".writing", reply.Snapshot);
                    File.Move(path + ".writing", path, overwrite: true);
                    seat.SnapshotDigest = SHA256.HashData(reply.Snapshot);
                }
                seat.PendingReply = reply.Body;
                Deliver();
            }
        }
        catch (OperationCanceledException) when (ct.IsCancellationRequested) { throw; }
        catch (Exception e)
        {
            // Retry the same request ID after ambiguous failures. Do not include
            // file paths, tickets, character IDs or any private items in the log.
            log.LogWarning("Retrying town inventory on port {Port} ({Reason})", worker.Port, e.GetType().Name);
        }

        void Deliver()
        {
            File.Delete(input);
            WriteReply(output, seat.PendingReply!);
            seat.PendingReply = null;
        }
    }

    private static ItemRepositoryCommitRequest? ReadCommand(string path, Guid character)
    {
        using var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
        if (file.Length is <= 0 or > ItemApiEndpoints.MaximumCommitBodyBytes) return null;
        try
        {
            var body = JsonSerializer.Deserialize<ItemCommitRequestContract>(file, JsonSerializerOptions.Web);
            if (body?.Mutations == null || body.Mutations.Count > InventoryBagLayout.CommitLimit(body.Operation)
                || !ItemApiContractMapper.TryToDomain(body, out var request, out _)
                || !ItemRecordRules.TryValidateCommit(request, out _) || !TownInventoryRules.InScope(request, character))
                return null;
            return request;
        }
        catch (JsonException) { return null; }
    }

    private async Task<InventoryReply> CommitItemsAsync(ItemRepositoryCommitRequest request, byte[] arrival,
        CancellationToken ct)
    {
        // ReadArrival always appends the marker outside the authenticated UTF-8 JSON.
        using var document = JsonDocument.Parse(arrival.AsMemory(0, arrival.Length - "\nregion"u8.Length));
        var root = document.RootElement;
        var progression = root.GetProperty("progression");
        var snapshot = root.GetProperty("items").Deserialize<LoadItemsResponse>(JsonSerializerOptions.Web)!;
        Dictionary<Guid, ItemRecord> items = [];
        foreach (var item in snapshot.Items)
        {
            if (!ItemApiContractMapper.TryToDomain(item, out var record, out _) || record.Owner != request.Actor
                || !items.TryAdd(record.ItemId, record)) return Failure(request, ItemRepositoryCommitStatus.ValidationFailed);
        }

        var rejected = TownInventoryRules.Reject(request, items, progression.GetProperty("classId").GetString()!,
            clock.GetUtcNow());
        ItemRepositoryCommitResult? replay = null;
        if (rejected != null || await IsDungeonActiveAsync(root.GetProperty("characterId").GetGuid(),
            root.GetProperty("steamId").GetString()!, ct))
        {
            // A durable receipt can outlive a lost reply or a dungeon handoff.
            // Never start a new transaction once the dungeon owns this character.
            var prior = await itemRepository.TryGetCommitResultAsync(request.RequestId, ct);
            if (prior == null) return Failure(request, rejected ?? ItemRepositoryCommitStatus.ValidationFailed);
            if (!ItemTransactionService.IsSameCommand(prior, request))
                return Failure(request, ItemRepositoryCommitStatus.IdempotencyConflict);
            replay = prior with { Status = ItemRepositoryCommitStatus.AlreadyCommitted };
            // Historical retries cannot replace a newer snapshot. If the seat
            // still has the original revisions, finish publishing the lost update.
            if (rejected != null) return Reply(replay);
        }

        foreach (var mutation in request.Mutations)
        {
            var next = mutation.NewRecord;
            if (next.LifecycleState == ItemLifecycleState.Active)
                items[next.ItemId] = next with { Revision = mutation.ExpectedRevision + 1 };
            else items.Remove(next.ItemId);
        }
        if (items.Count > TownEndpoints.MaximumItems || !TownEndpoints.ValidItems(request.Actor, items.Values.ToArray()))
            return Failure(request, ItemRepositoryCommitStatus.LocationConflict);

        // Enforce the same admission size limit before the transaction. Publish
        // only after the durable receipt agrees on every field and new revision.
        var updated = JsonSerializer.SerializeToUtf8Bytes(new
        {
            steamId = root.GetProperty("steamId"), name = root.GetProperty("name"),
            characterId = root.GetProperty("characterId"), progression,
            items = new LoadItemsResponse(items.Values.Select(ItemApiContractMapper.ToContract).ToArray())
        }, JsonSerializerOptions.Web);
        if (updated.Length > MaximumSeatBytes) return Failure(request, ItemRepositoryCommitStatus.ValidationFailed);
        var result = replay ?? await transactions.CommitAsync(request, ct);
        if (result.Status is not (ItemRepositoryCommitStatus.Committed or ItemRepositoryCommitStatus.AlreadyCommitted))
            return Reply(result);
        if (!ItemTransactionService.IsSameCommand(result, request))
            throw new InvalidDataException("Unexpected town inventory receipt.");
        return Reply(result, updated);
    }

    private InventoryReply Failure(ItemRepositoryCommitRequest request, ItemRepositoryCommitStatus status) =>
        Reply(new(status, request.RequestId, request.Operation, request.CommandFingerprint, request.Actor,
            request.AffectedQuantity, [], clock.GetUtcNow()));

    private static InventoryReply Reply(ItemRepositoryCommitResult result, byte[]? snapshot = null) =>
        new(JsonSerializer.Serialize(ItemApiContractMapper.ToContract(result), JsonSerializerOptions.Web), snapshot);
}
