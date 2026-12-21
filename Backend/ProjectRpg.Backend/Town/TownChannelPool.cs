using System.ComponentModel;
using System.Diagnostics;
using System.Net;
using System.Security.Cryptography;
using System.Text.Json;
using ProjectRpg.Backend.Api;
using ProjectRpg.Backend.Application;
using ProjectRpg.Backend.Contracts;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

namespace ProjectRpg.Backend.Town;

internal sealed class TownOptions
{
    public string Executable { get; set; } = "";
    public string Project { get; set; } = "";
    public string Address { get; set; } = "127.0.0.1";
    public int FirstPort { get; set; } = 17840;
    public int Capacity { get; set; } = 16;
    public int MaxProcesses { get; set; } = 4;
    public int IdleSeconds { get; set; } = 120;
    public bool DevelopmentNoSteam { get; set; }
}

internal sealed record TownAdmission(int Channel, string Address, Guid Ticket);

// One pool owns one host's port range. Both the game server and the pool run as
// the same OS account. Renaming pending to active competes atomically with expiry.
internal sealed partial class TownChannelPool : BackgroundService
{
    internal enum Region { Town, Field, Bellmarket, Crownward }
    private const int MaximumSeatBytes = 2 * 1024 * 1024;
    private sealed record Reservation(Guid Ticket, byte[] Digest, bool Portal)
    {
        public byte[]? SnapshotDigest;
        public string? PendingReply;
    }

    private sealed class Worker(int port, int number, string world, Region region, string directory, Process process)
    {
        public readonly int Port = port;
        public readonly int Number = number;
        public readonly string World = world;
        public readonly Region Region = region;
        public readonly string Directory = directory;
        public readonly Process Process = process;
        public readonly Dictionary<Guid, Reservation> Tickets = [];
        public readonly Dictionary<Guid, Transfer> Transfers = [];
        public readonly DateTime Started = DateTime.UtcNow;
        public DateTime LastOccupied = DateTime.UtcNow;
        public bool Ready;
        public DateTime? Closing;
    }

    private sealed record Transfer(Guid Request, Guid Character, Worker Destination, Guid Ticket)
    {
        public bool Published { get; set; }
    }

    private readonly object gate = new();
    private readonly List<Worker> workers = [];
    private readonly TownOptions options;
    private readonly ILogger<TownChannelPool> log;
    private readonly IDungeonSessionRepository dungeonSessions;
    private bool stopping;

    public TownChannelPool(IConfiguration configuration, IHostEnvironment environment, ILogger<TownChannelPool> log,
        ItemTransactionService transactions, IItemRepository itemRepository, IDungeonSessionRepository dungeonSessions,
        TimeProvider clock)
    {
        this.log = log;
        this.transactions = transactions;
        this.itemRepository = itemRepository;
        this.dungeonSessions = dungeonSessions;
        this.clock = clock;
        options = configuration.GetSection("TownChannels").Get<TownOptions>() ?? new();
        if (Enabled && (!Path.IsPathFullyQualified(options.Executable) || !File.Exists(options.Executable)
            || (options.Project.Length > 0 && (!Path.IsPathFullyQualified(options.Project) || !File.Exists(options.Project)))
            || !IPAddress.TryParse(options.Address, out var ip) || ip.AddressFamily != System.Net.Sockets.AddressFamily.InterNetwork
            || options.MaxProcesses is < 1 or > 128 || options.Capacity is < 1 or > 1024
            || options.FirstPort < 1024 || options.FirstPort > 65536 - options.MaxProcesses || options.IdleSeconds < 1
            || (options.DevelopmentNoSteam && !environment.IsDevelopment())))
            throw new InvalidOperationException("Invalid TownChannels configuration.");
    }

    public bool Enabled => options.Executable.Length > 0;

    // Both callers hold the same character gate as dungeon ticket issuance.
    // Waiting parties may still prepare their equipment in the region.
    internal async Task<bool> IsDungeonActiveAsync(Guid character, string steamId, CancellationToken ct)
    {
        var session = await dungeonSessions.GetActiveDungeonSessionForCharacterAsync(
            character, steamId, clock.GetUtcNow(), ct);
        return session?.State is DungeonSessionState.Loading or DungeonSessionState.InProgress;
    }

    // Commit the reservation synchronously before TownEndpoints releases this character's read gate.
    public Task<IResult> BeginAdmission(CharacterProgressionState state, LoadItemsResponse items,
        string steamId, string name, string world, CancellationToken ct, Region region = Region.Town)
    {
        Guid character = state.CharacterId;
        // Only the server-side seat contains the verified character, progression and items.
        // The browser response and travel URL still carry just an opaque single-use ticket.
        byte[] seat = JsonSerializer.SerializeToUtf8Bytes(new
        {
            steamId, name, characterId = character,
            progression = CharacterProgressionApiEndpoints.ToResponse(state), items
        }, JsonSerializerOptions.Web);
        if (seat.Length > MaximumSeatBytes)
            return Task.FromResult(Results.Conflict(new { error = "region_snapshot_too_large" }));
        Worker worker;
        Guid ticket;
        lock (gate)
        {
            if (!Enabled || stopping) return Task.FromResult(Results.StatusCode(503));
            Worker? existing = null;
            foreach (var candidate in workers.Where(w => w.Tickets.ContainsKey(character)))
            {
                var current = candidate.Tickets[character].Ticket;
                if (candidate.Ready) ReapSeat(candidate, character, current, DateTime.UtcNow);
                if (!candidate.Tickets.ContainsKey(character)) continue;
                if (candidate.Region != region || candidate.World != world || candidate.Tickets[character].Portal
                    || File.Exists(Seat(candidate, current, "active")))
                    return Task.FromResult(Results.Conflict());
                existing = candidate;
            }
            if (existing != null)
            {
                worker = existing;
                var prior = worker.Tickets[character];
                ticket = prior.Ticket;
                if (!SHA256.HashData(seat).AsSpan().SequenceEqual(prior.Digest))
                {
                    try { ticket = Reserve(worker, character, seat, replacing: prior); }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException)
                    {
                        if (File.Exists(Seat(worker, prior.Ticket, "active"))) return Task.FromResult(Results.Conflict());
                        return Task.FromResult(Results.StatusCode(503));
                    }
                }
            }
            else
            {
                var available = FindAvailable(world, region);
                if (available == null && !CanLaunch())
                {
                    var idle = workers.FirstOrDefault(w => (w.World != world || w.Region != region) && w.Ready && w.Closing == null &&
                        w.Tickets.Count == 0 && (DateTime.UtcNow - w.LastOccupied).TotalSeconds >= options.IdleSeconds);
                    if (idle != null) BeginClose(idle);
                    return Task.FromResult(Results.StatusCode(503));
                }
                worker = available ?? Launch(world, region);
                ticket = Reserve(worker, character, seat);
                if (worker.Tickets.Count == options.Capacity && CanLaunch() &&
                    FindAvailable(world, region) == null)
                {
                    // Keep the accepted seat even if starting the spare fails.
                    try { Launch(world, region); }
                    catch (Exception e) { log.LogWarning(e, "Could not start the next town channel"); }
                }
            }
        }
        return WaitForReadyAsync(worker, character, ticket, ct);
    }

    private async Task<IResult> WaitForReadyAsync(Worker worker, Guid character, Guid ticket, CancellationToken ct)
    {
        while (true)
        {
            lock (gate)
            {
                if (stopping || !workers.Contains(worker) || worker.Process.HasExited ||
                    !worker.Tickets.TryGetValue(character, out var current) || current.Ticket != ticket)
                    return Results.StatusCode(503);
                if (worker.Ready)
                {
                    if (!File.Exists(Seat(worker, ticket, "pending"))) return Results.Conflict();
                    return Results.Ok(new TownAdmission(worker.Number, $"{options.Address}:{worker.Port}", ticket));
                }
            }
            await Task.Delay(250, ct);
        }
    }

    private static string Seat(Worker worker, Guid ticket, string state) =>
        Path.Combine(worker.Directory, $"{ticket:N}.{state}");

    private Worker? FindAvailable(string world, Region region) =>
        workers.Where(w => w.World == world && w.Region == region && w.Closing == null && !w.Process.HasExited &&
            w.Tickets.Count < options.Capacity).OrderBy(w => w.Number).FirstOrDefault();

    private bool CanLaunch() => workers.Count < options.MaxProcesses;

    private Guid Reserve(Worker worker, Guid character, byte[] identity,
        bool portal = false, Reservation? replacing = null)
    {
        var next = new Reservation(Guid.NewGuid(), SHA256.HashData(identity), portal);
        string pending = Seat(worker, next.Ticket, "pending");
        string? retired = null;
        bool created = false;
        try
        {
            // The new ticket is private until this completes. Never overwrite bytes the game may already have read.
            using (var stream = new FileStream(pending, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                created = true;
                stream.Write(identity);
            }
            if (replacing == null)
                worker.Tickets.Add(character, next);
            else
            {
                // Compete with the server's pending -> active rename. Only the winner may own this seat.
                // A fresh tombstone name and the rename primitive avoid a link/unlink window on Unix.
                retired = Seat(worker, next.Ticket, "retired");
                File.Move(Seat(worker, replacing.Ticket, "pending"), retired, overwrite: true);
                worker.Tickets[character] = next;
            }
        }
        catch
        {
            if (created) File.Delete(pending);
            throw;
        }
        worker.LastOccupied = DateTime.UtcNow;
        if (retired != null)
        {
            try { File.Delete(retired); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                // Inert file, removed with the worker directory. Do not log its ticket.
                log.LogWarning("Deferred retired town reservation cleanup on port {Port}", worker.Port);
            }
        }
        return next.Ticket;
    }

    private Worker Launch(string world, Region region)
    {
        int port = Enumerable.Range(options.FirstPort, options.MaxProcesses).First(p => workers.All(w => w.Port != p));
        int number = Enumerable.Range(1, options.MaxProcesses)
            .First(n => workers.All(w => w.World != world || w.Region != region || w.Number != n));
        string dir = Directory.CreateTempSubdirectory("ProjectRpg-Town-").FullName;
        try
        {
            File.WriteAllText(Path.Combine(dir, "owner"), "");
            var start = new ProcessStartInfo(options.Executable) { UseShellExecute = false, CreateNoWindow = true };
            start.Environment.Remove("PROJECT_RPG_BACKEND_GAME_SERVER_TOKEN");
            start.Environment.Remove("PROJECT_RPG_GAME_SERVER_ID");
            start.Environment.Remove("PROJECT_RPG_DUNGEON_SESSION_ID");
            start.Environment["PROJECT_RPG_TOWN_DIRECTORY"] = dir;
            if (options.Project.Length > 0) start.ArgumentList.Add(options.Project);
            string map = region switch
            {
                Region.Town => "/Game/Maps/RegionTravel/L_Town",
                Region.Field => "/Game/Maps/RegionTravel/L_PortalField",
                Region.Bellmarket => "/Game/Maps/L_Bellmarket",
                Region.Crownward => "/Game/Maps/L_Crownward",
                _ => throw new ArgumentOutOfRangeException(nameof(region))
            };
            start.ArgumentList.Add($"{map}?MaxPlayers={options.Capacity}");
            foreach (var argument in new[] { "-server", "-unattended", "-NoLiveCoding", "-nosound", $"-port={port}",
                "-RPGManagedTown", $"-RPGRegionChannel={number}" })
                start.ArgumentList.Add(argument);
            if (options.DevelopmentNoSteam) start.ArgumentList.Add("-nosteam");
            // In uncooked local games the editor can synchronously scan every mounted package
            // after LoadMap, before the first listener tick. Keep on-demand scans and the
            // normal ready handshake. Cooked servers use their packaged registry.
            if (IsLocalEditor)
                start.ArgumentList.Add("-AssetGatherAll=false");
            var process = Process.Start(start) ?? throw new InvalidOperationException("Town server failed to launch.");
            var worker = new Worker(port, number, world, region, dir, process);
            workers.Add(worker);
            return worker;
        }
        catch { Directory.Delete(dir, true); throw; }
    }

    protected override Task ExecuteAsync(CancellationToken stoppingToken) =>
        Enabled ? Task.WhenAll(MaintainChannelsAsync(stoppingToken), PollItemsAsync(stoppingToken))
                : Task.CompletedTask;

    private async Task MaintainChannelsAsync(CancellationToken stoppingToken)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromSeconds(1));
        try
        {
            while (await timer.WaitForNextTickAsync(stoppingToken))
                lock (gate)
                {
                    foreach (var worker in workers.ToArray())
                        try { Maintain(worker); }
                        catch (Exception e) { log.LogError(e, "Town channel maintenance failed on port {Port}", worker.Port); }
                    foreach (var worker in workers.Where(w => w.Ready && w.Closing == null).ToArray())
                        try { MaintainTransfers(worker); }
                        catch (Exception e) { log.LogError(e, "Region handoff failed on port {Port}", worker.Port); }
                }
        }
        finally
        {
            Worker[] remaining;
            lock (gate)
            {
                stopping = true;
                remaining = workers.ToArray();
                foreach (var worker in remaining) BeginClose(worker);
            }
            await Task.WhenAll(remaining.Select(async worker =>
            {
                using var grace = new CancellationTokenSource(TimeSpan.FromSeconds(12));
                try { await worker.Process.WaitForExitAsync(grace.Token); }
                catch (OperationCanceledException) { }
                lock (gate) StopWorker(worker);
            }));
        }
    }

    private bool IsLocalEditor => options.DevelopmentNoSteam && options.Project.Length > 0;

    private void Maintain(Worker worker)
    {
        var now = DateTime.UtcNow;
        if (worker.Process.HasExited || now - worker.Closing > TimeSpan.FromSeconds(12) ||
            (!worker.Ready && now - worker.Started > TimeSpan.FromSeconds(IsLocalEditor ? 240 : 120)))
        {
            StopWorker(worker);
            return;
        }
        if (worker.Closing != null) return;
        File.SetLastWriteTimeUtc(Path.Combine(worker.Directory, "owner"), now);
        if (!worker.Ready)
        {
            if (!File.Exists(Path.Combine(worker.Directory, "ready"))) return;
            foreach (var reservation in worker.Tickets.Values)
                File.SetLastWriteTimeUtc(Seat(worker, reservation.Ticket, "pending"), now);
            worker.Ready = true;
            worker.LastOccupied = now;
        }
        foreach (var (character, reservation) in worker.Tickets.ToArray())
            ReapSeat(worker, character, reservation.Ticket, now);
        if (worker.Tickets.Count > 0) worker.LastOccupied = now;
        else if ((worker.Region != Region.Town || worker.Number != 1 || workers.Any(w => w.World != worker.World)) &&
            now - worker.LastOccupied >= TimeSpan.FromSeconds(options.IdleSeconds)) BeginClose(worker);
    }

    // Keep the original claim as the liveness marker. Replacing that file could
    // resurrect a disconnected seat. Only the pool publishes inventory updates.
    private static byte[]? ReadArrival(string active, Reservation reservation)
    {
        var identity = ReadVerified(active, reservation.Digest);
        if (identity == null || reservation.SnapshotDigest == null) return identity;
        return ReadVerified(Path.ChangeExtension(active, "snapshot"), reservation.SnapshotDigest);
    }

    private static byte[]? ReadVerified(string path, byte[] digest)
    {
        ReadOnlySpan<byte> suffix = "\nregion"u8;
        try
        {
            using var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            long length = file.Length;
            if (length <= 0 || length > MaximumSeatBytes + suffix.Length) return null;
            byte[] contents = new byte[(int)length];
            file.ReadExactly(contents);
            if (!SHA256.HashData(contents).AsSpan().SequenceEqual(digest)) return null;
            if (contents.AsSpan().EndsWith(suffix)) return contents;
            if (length > MaximumSeatBytes) return null;
            return [.. contents, .. suffix];
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            return null;
        }
    }

    private void MaintainTransfers(Worker source)
    {
        foreach (var (character, reservation) in source.Tickets)
        {
            var ticket = reservation.Ticket;
            string active = Seat(source, ticket, "active");
            string requestPath = Seat(source, ticket, "travel");
            if (!File.Exists(active) || !File.Exists(requestPath) ||
                reservation.PendingReply != null || File.Exists(Seat(source, ticket, "items")) ||
                File.Exists(Seat(source, ticket, "receipt")) ||
                !Guid.TryParseExact(File.ReadAllText(requestPath), "N", out var request)) continue;

            source.Transfers.TryGetValue(ticket, out var transfer);
            if (transfer != null && transfer.Request != request)
            {
                CancelPending(transfer);
                source.Transfers.Remove(ticket);
                transfer = null;
            }
            string reply = Seat(source, request, "arrival");
            if (transfer == null)
            {
                if (File.Exists(reply)) continue;
                if (source.Region is Region.Bellmarket or Region.Crownward)
                {
                    WriteReply(reply, "unavailable");
                    continue;
                }
                var region = source.Region == Region.Town ? Region.Field : Region.Town;
                if (workers.Any(w => w != source && w.Tickets.ContainsKey(character)))
                {
                    WriteReply(reply, "unavailable");
                    continue;
                }
                var identity = ReadArrival(active, reservation);
                if (identity == null)
                {
                    WriteReply(reply, "unavailable");
                    continue;
                }
                var destination = FindAvailable(source.World, region);
                if (destination == null && CanLaunch())
                {
                    try
                    {
                        destination = Launch(source.World, region);
                    }
                    catch (Exception e) when (e is Win32Exception or IOException or UnauthorizedAccessException or InvalidOperationException)
                    {
                        log.LogWarning(e, "Could not start the {Region} channel for a handoff from port {Port}", region, source.Port);
                        WriteReply(reply, "unavailable");
                        continue;
                    }
                }
                if (destination == null)
                {
                    if (workers.Any(w => w.Closing != null)) continue;
                    var idle = workers.FirstOrDefault(w => w != source && w.Ready &&
                        w.Tickets.Count == 0 && (w.World != source.World || w.Region != region));
                    if (idle != null)
                    {
                        BeginClose(idle);
                        continue;
                    }
                    WriteReply(reply, "unavailable");
                    continue;
                }
                var nextTicket = Reserve(destination, character, identity, portal: true);
                transfer = new Transfer(request, character, destination, nextTicket);
                source.Transfers.Add(ticket, transfer);
            }
            if (transfer.Published) continue;
            if (!workers.Contains(transfer.Destination) || transfer.Destination.Process.HasExited)
            {
                WriteReply(reply, "unavailable");
                source.Transfers.Remove(ticket);
            }
            else if (transfer.Destination.Ready)
            {
                WriteReply(reply, $"{options.Address}:{transfer.Destination.Port}\n{transfer.Ticket:D}");
                transfer.Published = true;
            }
        }

        foreach (var (ticket, transfer) in source.Transfers.ToArray())
        {
            if (File.Exists(Seat(source, ticket, "active")) && File.Exists(Seat(source, ticket, "travel"))) continue;
            if (!transfer.Published) CancelPending(transfer);
            File.Delete(Seat(source, transfer.Request, "arrival"));
            source.Transfers.Remove(ticket);
        }
    }

    private void CancelPending(Transfer transfer)
    {
        var destination = transfer.Destination;
        if (!workers.Contains(destination)) return;
        File.Delete(Seat(destination, transfer.Ticket, "pending"));
        if (!File.Exists(Seat(destination, transfer.Ticket, "active")) &&
            destination.Tickets.TryGetValue(transfer.Character, out var current) && current.Ticket == transfer.Ticket)
            destination.Tickets.Remove(transfer.Character);
    }

    private static void WriteReply(string path, string content)
    {
        string pending = path + ".writing";
        File.WriteAllText(pending, content);
        File.Move(pending, path, overwrite: true);
    }

    private static void ReapSeat(Worker worker, Guid character, Guid ticket, DateTime now)
    {
        var pending = Seat(worker, ticket, "pending");
        if (File.Exists(pending))
        {
            if (now - File.GetLastWriteTimeUtc(pending) < TimeSpan.FromSeconds(90)) return;
            File.Delete(pending);
        }
        if (!File.Exists(Seat(worker, ticket, "active")))
        {
            worker.Tickets.Remove(character);
            foreach (var extension in new[] { "items", "receipt", "receipt.writing", "snapshot", "snapshot.writing", "walking" })
                File.Delete(Seat(worker, ticket, extension));
        }
    }

    private static void BeginClose(Worker worker)
    {
        // Removing the manager heartbeat asks the game to exit on its next tick.
        File.Delete(Path.Combine(worker.Directory, "owner"));
        worker.Closing ??= DateTime.UtcNow;
    }

    private void StopWorker(Worker worker)
    {
        if (!worker.Process.HasExited)
        {
            worker.Process.Kill();
            if (!worker.Process.WaitForExit(5000)) return;
        }
        if (Directory.Exists(worker.Directory)) Directory.Delete(worker.Directory, true);
        workers.Remove(worker);
        foreach (var transfer in worker.Transfers.Values)
            if (!transfer.Published) CancelPending(transfer);
        worker.Process.Dispose();
    }
}
