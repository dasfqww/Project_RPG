using System.Collections.Concurrent;
using System.Text.Json;
using Npgsql;

namespace ProjectRpg.Backend.Town;

// UTC milliseconds, including the server's first rope contact. No combat stream.
internal enum FreightPhase { Normal, Danger, Delayed, Restored }
internal sealed record FreightOrder(Guid Id, string Action, long Round, int Attempt, long Version, long At);
internal sealed record FreightEntry(long Round, long Start, long End, bool Rescued, long Reply = 0);
internal sealed record FreightReceipt(Guid Id, long Version, long At);
internal sealed class FreightJournal
{
    public long Version { get; set; } = 1;
    public long Round { get; set; }
    public int Attempt { get; set; }
    public FreightPhase Phase { get; set; }
    public long Start { get; set; }
    public long Until { get; set; }
    public long DangerSince { get; set; }
    public long Rope { get; set; }
    public List<FreightEntry> Entries { get; set; } = [];
    public List<FreightReceipt> Receipts { get; set; } = [];

    private void Change(FreightPhase phase, long at, long duration)
    {
        Phase = phase;
        Start = at;
        Until = at + duration;
        if (phase is FreightPhase.Danger or FreightPhase.Delayed)
            Until = Math.Min(Until, DangerSince + 600_000);
        if (phase == FreightPhase.Danger) Attempt++;
        Rope = 0;
        Version++;
    }

    // Catch up from the actual deadlines, even if every worker was offline.
    public void Advance(long now)
    {
        while (Phase != FreightPhase.Normal && now >= Until)
        {
            if (Phase == FreightPhase.Restored)
                Change(FreightPhase.Normal, Until, 300_000);
            else if (Until == DangerSince + 600_000)
            {
                Entries.Insert(0, new(Round, DangerSince, Until, false));
                Change(FreightPhase.Normal, Until, 300_000);
            }
            else if (Phase == FreightPhase.Danger)
                Change(FreightPhase.Delayed, Until, 60_000);
            else
                Change(FreightPhase.Danger, Until, 180_000);
        }
        if (Entries.RemoveAll(e => e.End + (e.Rescued ? 900_000 : 0) + 86_400_000 <= now) > 0)
            Version++;
        if (Receipts.RemoveAll(r => r.At + 90_000_000 <= now) > 0) Version++;
    }

    public long Apply(FreightOrder order, long now)
    {
        if (Receipts.Find(r => r.Id == order.Id) is { } prior) return prior.Version;
        if (order.Id == Guid.Empty || order.Round != Round || order.Attempt != Attempt ||
            order.Version > Version || order.Version < 1 || order.At < Start || order.At > now) return 0;
        switch (order.Action)
        {
            case "approach" when Phase == FreightPhase.Normal && order.At >= Until && order.Version == Version:
                Round++;
                Attempt = 0;
                DangerSince = order.At;
                Change(FreightPhase.Danger, DangerSince, 180_000);
                Advance(now);
                break;
            case "rope" when Phase == FreightPhase.Danger && (Rope == 0 || order.At < Rope):
                Rope = order.At;
                Until = Math.Min(Until, Rope + 90_000);
                Version++;
                Advance(now);
                break;
            case "rescue" when Phase == FreightPhase.Danger && Rope > 0 && order.At >= Rope:
                Entries.Insert(0, new(Round, DangerSince, now, true));
                Change(FreightPhase.Restored, now, 900_000);
                break;
            case "reply" when Phase == FreightPhase.Restored && Entries[0].Reply == 0:
                Entries[0] = Entries[0] with { Reply = now };
                Version++;
                break;
            default:
                return 0;
        }
        Receipts.Add(new(order.Id, Version, now));
        return Version;
    }
}

// Both providers run the same transition function while holding the route lock.
// Snapshots are serialized before releasing it. No mutable objects escape.
internal sealed class FreightStore(TimeProvider clock, NpgsqlDataSource? database = null)
{
    private const string Route = "gwangchon.flour";
    private readonly ConcurrentDictionary<string, FreightJournal> memory = new(StringComparer.Ordinal);
    private long Now => clock.GetUtcNow().ToUnixTimeMilliseconds();
    private FreightJournal New(long now) => new() { Start = now, Until = now + 300_000 };

    private string Step(FreightJournal state, IReadOnlyList<FreightOrder> orders)
    {
        long now = Now;
        state.Advance(now);
        var results = orders.Select(o => new { o.Id, Accepted = state.Apply(o, now) }).ToArray();
        return JsonSerializer.Serialize(new { state.Round, state.Attempt, state.Version, state.Phase,
            state.Start, state.Until, state.Rope, state.Entries, Results = results, Now = now });
    }

    public async Task<string> SyncAsync(string world, IReadOnlyList<FreightOrder> orders, CancellationToken ct)
    {
        if (database is null)
        {
            var state = memory.GetOrAdd(world, _ => New(Now));
            lock (state) return Step(state, orders);
        }

        await using var connection = await database.OpenConnectionAsync(ct);
        await using var tx = await connection.BeginTransactionAsync(ct);
        NpgsqlCommand Command(string sql)
        {
            var cmd = new NpgsqlCommand(sql, connection, tx);
            cmd.Parameters.AddWithValue("world", world);
            cmd.Parameters.AddWithValue("route", Route);
            return cmd;
        }
        await using var read = Command("""
            SELECT journal::text FROM world_freight WHERE world_id=@world AND route_id=@route FOR UPDATE
            """);
        if (await read.ExecuteScalarAsync(ct) is not string body)
        {
            await using var create = Command("""
                INSERT INTO world_freight VALUES (@world, @route, 1, @body::jsonb) ON CONFLICT DO NOTHING
                """);
            create.Parameters.AddWithValue("body", JsonSerializer.Serialize(New(Now)));
            await create.ExecuteNonQueryAsync(ct);
            body = (string)(await read.ExecuteScalarAsync(ct))!;
        }
        var journal = JsonSerializer.Deserialize<FreightJournal>(body)!;
        long previous = journal.Version;
        string snapshot = Step(journal, orders);
        if (previous != journal.Version)
        {
            await using var write = Command("""
                UPDATE world_freight SET revision=@next, journal=@body::jsonb
                WHERE world_id=@world AND route_id=@route AND revision=@previous
                """);
            write.Parameters.AddWithValue("next", journal.Version);
            write.Parameters.AddWithValue("body", JsonSerializer.Serialize(journal));
            write.Parameters.AddWithValue("previous", previous);
            if (await write.ExecuteNonQueryAsync(ct) != 1) throw new InvalidOperationException("Freight revision drift");
        }
        await tx.CommitAsync(ct);
        return snapshot;
    }
}
