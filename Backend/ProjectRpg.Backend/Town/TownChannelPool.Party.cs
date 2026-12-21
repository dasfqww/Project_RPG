using System.Buffers.Text;
using System.Runtime.CompilerServices;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Serialization;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;
using PartyAction = ProjectRpg.Backend.Town.TownPartyEndpoints.Action;

namespace ProjectRpg.Backend.Town;

internal sealed partial class TownChannelPool
{
    // Opaque handles live only for the claimed reservation. They are never
    // join tickets, database keys, platform IDs or a replacement for admission.
    private sealed class PartySeat(Guid character, string steamId, string name)
    {
        public readonly Guid Id = Guid.NewGuid();
        public readonly Guid Character = character;
        public readonly string SteamId = steamId;
        public readonly string Name = name;
        public readonly List<Invite> Inbox = [];
        public readonly Queue<DateTimeOffset> Sent = [];
    }

    private sealed record Invite(Guid Id, Guid Sender, Guid SenderCharacter, Guid SessionId, long Revision,
        int Size, DateTimeOffset Expires, string DungeonId, string Difficulty);

    private readonly record struct PeerView(Guid Id, string Name,
        [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)] bool Walking);
    private readonly record struct InviteView(Guid Id, string Name, string DungeonId, string Difficulty);
    private sealed record PartyView(PeerView[] Peers, InviteView[] Invites,
        [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)] long LobbyRevision = 0);
    private static readonly IResult EmptyInbox = Results.Ok(new PartyView([], []));

    private readonly ConditionalWeakTable<Reservation, PartySeat> partySeats = new();

    // On subsequent reads the name and public handle are already known, but
    // both files still have to match the pool's digests. Hash their streams
    // directly instead of building and copying a full travel document.
    private static bool MatchesPartyDigest(string path, byte[] expected)
    {
        try
        {
            using var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            if (file.Length is <= 0 or > MaximumSeatBytes + 7) return false;
            Span<byte> hash = stackalloc byte[SHA256.HashSizeInBytes];
            SHA256.HashData(file, hash);
            return hash.SequenceEqual(expected);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    // Requires gate. A portal can briefly have two live reservations. Do not
    // allow either side to recruit until the handoff has completed.
    private PartySeat? FindPartySeat(Worker worker, Guid character)
    {
        if (stopping || !workers.Contains(worker) || worker.Closing != null || !worker.Ready || worker.Process.HasExited
            || !worker.Tickets.TryGetValue(character, out var seat) || worker.Transfers.ContainsKey(seat.Ticket)
            || File.Exists(Seat(worker, seat.Ticket, "travel"))
            || workers.Any(w => w != worker && w.Tickets.TryGetValue(character, out var other)
                && (File.Exists(Seat(w, other.Ticket, "active")) || File.Exists(Seat(w, other.Ticket, "pending")))))
            return null;
        var active = Seat(worker, seat.Ticket, "active");
        if (!File.Exists(active)) return null;
        if (partySeats.TryGetValue(seat, out var known))
        {
            if (!MatchesPartyDigest(active, seat.Digest) || (seat.SnapshotDigest != null
                && !MatchesPartyDigest(Seat(worker, seat.Ticket, "snapshot"), seat.SnapshotDigest))) return null;
            return known;
        }
        var arrival = ReadArrival(active, seat);
        if (arrival == null) return null;
        using var doc = JsonDocument.Parse(arrival.AsMemory(0, arrival.Length - "\nregion"u8.Length));
        var root = doc.RootElement;
        if (root.GetProperty("characterId").GetGuid() != character
            || root.GetProperty("steamId").GetString() is not string steamId
            || root.GetProperty("name").GetString() is not string name) return null;
        var peer = new PartySeat(character, steamId, name);
        partySeats.Add(seat, peer);
        return peer;
    }

    // Allow other guests to join, but never carry an invitation across a
    // leave, leadership change, departure or cancellation. Each advances the
    // lobby revision without a corresponding increase in roster size.
    private static bool CanRecruit(DungeonSession? session, PartySeat leader, int maximum, DateTimeOffset now,
        Invite? invite = null) =>
        session is { State: DungeonSessionState.Waiting, DepartureRequestedAt: null, ServerId: null }
        && session.LobbyRevision > 0 && session.ExpiresAt > now && session.LeaderCharacterId == leader.Character
        && session.Members.Count < maximum && session.Members.All(m => m.LeaseExpiresAt > now)
        && session.Members.Any(m => m.CharacterId == leader.Character && m.SteamId == leader.SteamId)
        && (invite == null || (invite.Expires > now && session.DungeonSessionId == invite.SessionId
            && session.DungeonId == invite.DungeonId && session.Difficulty == invite.Difficulty
            && session.LobbyRevision - invite.Revision == session.Members.Count - invite.Size));

    private (Worker Worker, PartySeat Actor)? FindPartyActor(Guid character, string steamId)
    {
        foreach (var worker in workers)
            if (worker.Tickets.ContainsKey(character) && FindPartySeat(worker, character) is { } self
                && self.SteamId == steamId) return (worker, self);
        return null;
    }

    private static Guid ReadWalkingPair(Worker worker, PartySeat seat)
    {
        string path = Seat(worker, worker.Tickets[seat.Character].Ticket, "walking");
        if (!File.Exists(path)) return Guid.Empty;
        try
        {
            using var file = File.OpenHandle(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            Span<byte> bytes = stackalloc byte[32];
            if (RandomAccess.GetLength(file) == bytes.Length && RandomAccess.Read(file, bytes, 0) == bytes.Length
                && Utf8Parser.TryParse(bytes, out Guid pair, out int read, 'N') && read == bytes.Length)
                return pair;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        return Guid.Empty;
    }

    // Only the verified field seats in this list can match. The server's
    // transient pair ID never becomes a public handle or a party invitation.
    private static PartySeat? FindWalkingPeer(Worker worker, PartySeat actor, Dictionary<Guid, PartySeat> peers)
    {
        if (worker.Region != Region.Field || peers.Count == 0) return null;
        var pair = ReadWalkingPair(worker, actor);
        if (pair == Guid.Empty) return null;
        PartySeat? match = null;
        foreach (var peer in peers.Values)
        {
            if (ReadWalkingPair(worker, peer) != pair) continue;
            if (match != null) return null; // Ambiguous pair.
            match = peer;
        }
        return match;
    }

    private IResult PartyList(Worker worker, PartySeat actor, int maximum, bool inboxOnly,
        Dictionary<Guid, DungeonSession?> sessions, DungeonSession? party)
    {
        // A sender can rejoin on a different seat before an older invitation
        // expires. Read each sender once and match its current handle below.
        var now = clock.GetUtcNow();
        IEnumerable<Guid> candidates = worker.Tickets.Keys;
        if (inboxOnly)
            candidates = actor.Inbox.Select(i => i.SenderCharacter).Distinct();
        else if (party != null)
            candidates = CanRecruit(party, actor, maximum, now)
                ? worker.Tickets.Keys.Except(party.Members.Select(m => m.CharacterId))
                : [];
        var peers = candidates.Where(key => key != actor.Character)
            .Select(key => FindPartySeat(worker, key)).OfType<PartySeat>()
            .Where(p => p.SteamId != actor.SteamId).ToDictionary(p => p.Id);
        var walkingPeer = inboxOnly ? null : FindWalkingPeer(worker, actor, peers);
        actor.Inbox.RemoveAll(i => sessions.TryGetValue(i.Id, out var session)
            && (!peers.TryGetValue(i.Sender, out var leader) || !CanRecruit(session, leader, maximum, now, i)));
        return Results.Ok(new PartyView(
            inboxOnly ? [] : peers.Values.Select(p => new PeerView(p.Id, p.Name, p == walkingPeer)).ToArray(),
            actor.Inbox.Where(i => sessions.ContainsKey(i.Id))
                .Select(i => new InviteView(i.Id, peers[i.Sender].Name, i.DungeonId, i.Difficulty)).ToArray(),
            !inboxOnly && party?.LeaderCharacterId == actor.Character ? party.LobbyRevision : 0));
    }

    private async Task<IResult> ReadPartyAsync(Guid character, string steamId, IGameRepository repository,
        int maximum, bool inboxOnly, CancellationToken ct)
    {
        Worker worker;
        PartySeat actor;
        Invite[] inbox;
        lock (gate)
        {
            if (FindPartyActor(character, steamId) is not { } current) return Results.Conflict();
            (worker, actor) = current;
            if (actor.Inbox.Count != 0)
            {
                var now = clock.GetUtcNow();
                actor.Inbox.RemoveAll(i => i.Expires <= now);
            }
            if (inboxOnly && actor.Inbox.Count == 0) return EmptyInbox;
            inbox = actor.Inbox.ToArray();
        }

        Dictionary<Guid, DungeonSession?> sessions = [];
        var party = await repository.GetActiveDungeonSessionForCharacterAsync(
            character, steamId, clock.GetUtcNow(), ct);
        foreach (var invitation in inbox)
            sessions[invitation.Id] = party != null ? null : await repository.GetDungeonSessionAsync(
                invitation.SessionId, clock.GetUtcNow(), ct);
        lock (gate)
        {
            if (FindPartySeat(worker, character) != actor) return Results.Conflict();
            return PartyList(worker, actor, maximum, inboxOnly, sessions, party);
        }
    }

    internal async Task<IResult> PartyAsync(Guid character, string steamId, PartyAction action, Guid id,
        IGameRepository repository, int maximum, CancellationToken ct)
    {
        if (action is PartyAction.List or PartyAction.Inbox)
            return await ReadPartyAsync(character, steamId, repository, maximum, action == PartyAction.Inbox, ct);
        Worker worker;
        PartySeat sender, recipient;
        Invite? accepted = null;
        lock (gate)
        {
            if (FindPartyActor(character, steamId) is not { } current) return Results.Conflict();
            worker = current.Worker;
            var actor = current.Actor;
            if (action == PartyAction.Invite)
            {
                // Only a handle previously issued for this live channel can match.
                var target = worker.Tickets.FirstOrDefault(p => partySeats.TryGetValue(p.Value, out var peer)
                    && peer.Id == id);
                if (target.Key == Guid.Empty || FindPartySeat(worker, target.Key) is not { } guest
                    || guest.SteamId == steamId) return Results.Conflict();
                sender = actor;
                recipient = guest;
            }
            else
            {
                accepted = actor.Inbox.Find(i => i.Id == id);
                if (accepted == null || FindPartySeat(worker, accepted.SenderCharacter) is not { } leader
                    || leader.Id != accepted.Sender) return Results.Conflict();
                sender = leader;
                recipient = actor;
            }
        }

        // Keep database calls outside the channel lock. Recheck both exact
        // reservation objects before publishing or consuming an invitation.
        var joined = await repository.GetActiveDungeonSessionForCharacterAsync(recipient.Character,
            recipient.SteamId, clock.GetUtcNow(), ct);
        var party = await repository.GetActiveDungeonSessionForCharacterAsync(sender.Character,
            sender.SteamId, clock.GetUtcNow(), ct);
        lock (gate)
        {
            var now = clock.GetUtcNow();
            if (FindPartySeat(worker, sender.Character) != sender || FindPartySeat(worker, recipient.Character) != recipient
                || joined != null || !CanRecruit(party, sender, maximum, now, accepted))
                return Results.Conflict();

            if (accepted != null)
            {
                if (!recipient.Inbox.Remove(accepted)) return Results.Conflict();
                // The existing join endpoint still checks ownership, content,
                // progression, capacity, leases and the departure fence.
                return Results.Ok(new { sessionId = accepted.SessionId });
            }

            recipient.Inbox.RemoveAll(i => i.Expires <= now
                || (i.Sender == sender.Id && !CanRecruit(party, sender, maximum, now, i)));
            if (recipient.Inbox.Any(i => i.Sender == sender.Id)) return Results.Ok(new { });
            while (sender.Sent.TryPeek(out var sent) && sent.AddMinutes(1) <= now) sender.Sent.Dequeue();
            if (sender.Sent.Count >= 8 || recipient.Inbox.Count >= 4) return Results.StatusCode(429);
            sender.Sent.Enqueue(now);
            recipient.Inbox.Add(new(Guid.NewGuid(), sender.Id, sender.Character, party!.DungeonSessionId,
                party.LobbyRevision, party.Members.Count, now.AddSeconds(60), party.DungeonId, party.Difficulty));
            return Results.Ok(new { });
        }
    }
}
