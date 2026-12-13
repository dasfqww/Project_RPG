using System.Net;
using System.Net.Http.Headers;
using System.Net.Http.Json;
using System.Text.Json;
using Microsoft.AspNetCore.Hosting;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using ProjectRpg.Backend.Configuration;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

[assembly: HostingStartup(typeof(FirstBossDuoFixture))]

// Simulate the previous solo process through normal repository settlement before HTTP starts.
// The production host and the packaged profile have no fixture dependency.
public sealed class FirstBossDuoFixture : IHostingStartup
{
    public void Configure(IWebHostBuilder builder) =>
        builder.ConfigureServices(services => services.AddHostedService<Campaign>());

    private sealed class Campaign(IGameRepository game, IHostEnvironment environment, IConfiguration config) : IHostedService
    {
        public async Task StartAsync(CancellationToken ct)
        {
            if (game is not InMemoryGameRepository || !environment.IsDevelopment()
                || config[DungeonDevelopmentProfiles.Setting] is not ("FirstBossDuo" or "FirstBossParty"))
                throw new InvalidOperationException("Duo fixture requires an isolated development memory host.");
            const string server = "duo-test-intro";
            var now = DateTimeOffset.UtcNow.AddMinutes(-1);
            foreach (string owner in FirstBossDuoTests.Owners)
            {
                await game.UpsertAccountAsync(new(owner, owner, false, false), now, ct);
                var character = await game.CreateCharacterAsync(owner, "Duo" + owner[^3..], now, ct);
                foreach (string stage in new[] { FirstSliceProgression.Training, FirstSliceProgression.Intro1,
                             FirstSliceProgression.Intro2, FirstSliceProgression.Intro3 })
                {
                    var session = await game.CreateDungeonSessionAsync(owner, character.CharacterId,
                        stage, "Normal", now, now.AddHours(1), ct);
                    Guid id = session.DungeonSessionId;
                    await game.AssignDungeonServerAsync(id, server, "127.0.0.1:19987", now, now.AddHours(1), ct);
                    await game.StartDungeonSessionAsync(id, server, now, now.AddHours(1), ct);
                    await game.EnqueueDungeonRewardSettlementAsync(id, server, FirstSliceProgression.RewardVersion,
                        new string('a', 64), [], [], now, ct);
                    await game.ClaimNextDungeonRewardSettlementAsync(server, now, now.AddMinutes(1), ct);
                    await game.CompleteDungeonRewardSettlementAsync(id, server, now, ct);
                    now = now.AddSeconds(1);
                }
            }
        }

        public Task StopAsync(CancellationToken ct) => Task.CompletedTask;
    }
}

internal static class FirstBossDuoTests
{
    internal static readonly string[] Owners = ["76561198000003101", "76561198000003102", "76561198000003103", "76561198000003104", "76561198000003105"];
    private const string Boss = FirstSliceProgression.Boss;
    private const string BossMap = "/Game/Maps/Progression/L_ChapterOneBoss";

    public static async Task Run()
    {
        foreach (string profile in new[] { "ChapterOne", "FirstBossDuo" })
        {
            var settings = new ConfigurationManager { [DungeonDevelopmentProfiles.Setting] = profile };
            var catalog = DungeonDevelopmentProfiles.Resolve(settings, new TestEnvironment("Testing"), AppContext.BaseDirectory);
            bool duo = profile == "FirstBossDuo";
            string size = duo ? "2" : "1";
            Require(settings["DungeonSessions:MinimumDeparturePartySize"] == size
                && settings["DungeonSessions:MaxPartySize"] == size
                && catalog.AllowedSelections.Count == (duo ? 1 : 7)
                && catalog.GetMapPackage(Boss, "Normal") == BossMap
                && (catalog.GetSelectionError(Boss, "Hard") != null) == duo, "Unexpected " + profile + " catalog or capacity.");
        }
        using ProfileHost production = new("Production", "FirstBossDuo");
        await production.ExpectRejectionAsync("Dungeon development profiles require Development or Testing.");
        Console.WriteLine("PASS FirstBossDuo isolated catalog, unchanged solo ChapterOne and Production rejection");

        await CheckParty("FirstBossDuo", 2);
        await CheckParty("FirstBossParty", 3);
        await CheckParty("FirstBossParty", 4);
    }

    private static async Task CheckParty(string profile, int count)
    {
        using ProfileHost host = new("Development", profile);
        using HttpClient http = new() { BaseAddress = await host.StartAsync(), Timeout = TimeSpan.FromSeconds(10) };
        async Task<JsonElement> Send(string path, string? token, object? body = null, HttpStatusCode expected = HttpStatusCode.OK)
        {
            using HttpRequestMessage request = new(body == null ? HttpMethod.Get : HttpMethod.Post, "/api/" + path);
            if (token != null) request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
            if (body != null) request.Content = JsonContent.Create(body);
            using var response = await http.SendAsync(request);
            Require(response.StatusCode == expected, $"Duo {path}: expected {expected}, got {response.StatusCode}.");
            return expected == HttpStatusCode.NoContent ? default : await response.Content.ReadFromJsonAsync<JsonElement>();
        }
        var players = new List<(string Token, Guid Character)>();
        foreach (string owner in Owners)
        {
            var auth = await Send("auth/steam-ticket", null, new { ticket = "dev:" + owner });
            string token = auth.GetProperty("accessToken").GetString()!;
            var roster = await Send("characters", token);
            Require(roster.GetArrayLength() == 1, "Expected one campaign character per account.");
            var character = roster[0].GetProperty("characterId").GetGuid();
            var growth = await Send($"characters/{character}/progression", token);
            Require(growth.GetProperty("milestones").GetInt32() == 15, "Solo campaign settlement must precede duo admission.");
            players.Add((token, character));
        }
        var leader = players[0];
        var ally = players[1];
        var fresh = (await Send("characters", ally.Token, new { name = "DuoFresh" }, HttpStatusCode.Created))
            .GetProperty("characterId").GetGuid();
        const string sessions = "dungeon-sessions";
        object Selection(Guid characterId, string dungeonId = Boss, string difficulty = "Normal") =>
            new { characterId, dungeonId, difficulty };
        await Send(sessions, leader.Token, Selection(leader.Character, FirstSliceProgression.Training), HttpStatusCode.BadRequest);
        await Send(sessions, leader.Token, Selection(leader.Character, Boss, "Hard"), HttpStatusCode.BadRequest);
        var locked = await Send(sessions, ally.Token, Selection(fresh), HttpStatusCode.Conflict);
        Require(locked.GetProperty("error").GetString() == "progression_prerequisite_not_met", "Fresh leader admitted.");
        var lobby = await Send(sessions, leader.Token, Selection(leader.Character), HttpStatusCode.Created);
        var id = lobby.GetProperty("dungeonSessionId").GetGuid();
        string path = $"{sessions}/{id}";
        object Departure(JsonElement state) => new
        {
            characterId = leader.Character, requestId = Guid.NewGuid(), expectedLobbyRevision = state.GetProperty("lobbyRevision").GetInt64()
        };
        var solo = await Send(path + "/departure", leader.Token, Departure(lobby), HttpStatusCode.Conflict);
        Require(solo.GetProperty("error").GetString() == "dungeon_party_not_ready", "Solo departure did not check capacity.");
        var claim = new { serverId = "duo-test-boss", serverAddress = "127.0.0.1:19988" };
        await Send(sessions + "/claim", host.AdminToken, claim, HttpStatusCode.NoContent);
        var denied = await Send(path + "/members", ally.Token, new { characterId = fresh }, HttpStatusCode.Conflict);
        Require(denied.GetProperty("error").GetString() == "progression_prerequisite_not_met", "Locked sibling joined.");
        var party = await Send(path + "/members", ally.Token, new { characterId = ally.Character });
        Require(party.GetProperty("members").GetArrayLength() == 2, "Second player missing.");
        if (count > 2)
            await Send(path + "/departure", leader.Token, Departure(party), HttpStatusCode.Conflict);
        foreach (var player in players.Skip(2).Take(count - 2))
            party = await Send(path + "/members", player.Token, new { characterId = player.Character });
        Require(party.GetProperty("members").GetArrayLength() == count, "Wrong party size.");
        var outsider = players[count];
        if (count is 2 or 4)
            await Send(path + "/members", outsider.Token, new { characterId = outsider.Character }, HttpStatusCode.Conflict);
        await Send(path + "/departure", leader.Token, Departure(party));
        var assigned = await Send(sessions + "/claim", host.AdminToken, claim);
        Require(assigned.GetProperty("dungeonSessionId").GetGuid() == id && assigned.GetProperty("difficulty").GetString() == "Normal"
            && assigned.GetProperty("serverMapPackage").GetString() == BossMap, "Wrong duo allocation.");
        Console.WriteLine($"PASS {profile} HTTP undersized and locked admission denied, Normal assigned for {count}");
        string serverToken = assigned.GetProperty("gameServerAccessToken").GetString()!;
        await Send(path + "/start", serverToken, new { claim.serverId });
        await Send("join-tickets", outsider.Token, new { dungeonSessionId = id, characterId = outsider.Character }, HttpStatusCode.Conflict);
        foreach (var player in players.Take(count))
        {
            var ticket = await Send("join-tickets", player.Token, new { dungeonSessionId = id, characterId = player.Character });
            var member = await Send("join-tickets/consume", serverToken, new { claim.serverId, joinTicket = ticket.GetProperty("joinTicket").GetString() });
            Require(member.GetProperty("characterId").GetGuid() == player.Character
                && member.GetProperty("dungeonSessionId").GetGuid() == id, "Ticket resolved to wrong character or dungeon.");
        }
        Console.WriteLine($"PASS {profile} HTTP {count} tickets consumed by assigned server, outsider denied");
    }

    private static void Require(bool value, string message) { if (!value) throw new TestFailure(message); }
}
