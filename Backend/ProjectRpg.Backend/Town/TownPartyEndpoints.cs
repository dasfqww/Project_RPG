using Microsoft.Extensions.Options;
using ProjectRpg.Backend.Authentication;
using ProjectRpg.Backend.Configuration;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

namespace ProjectRpg.Backend.Town;

internal static class TownPartyEndpoints
{
    internal enum Action { List, Inbox, Invite, Accept }
    private sealed record Selection(Guid Id);

    public static void MapTownParty(this WebApplication app)
    {
        var group = app.MapGroup("/api/characters/{characterId:guid}/town/party");
        group.MapGet("", (Guid characterId, HttpContext http, TownChannelPool pool, IGameRepository repository,
            IOptions<DungeonSessionOptions> options) => Handle(characterId, http, pool, repository, options, Action.List));
        group.MapGet("/inbox", (Guid characterId, HttpContext http, TownChannelPool pool, IGameRepository repository,
            IOptions<DungeonSessionOptions> options) => Handle(characterId, http, pool, repository, options, Action.Inbox));
        group.MapPost("/invite", (Guid characterId, Selection selection, HttpContext http, TownChannelPool pool,
            IGameRepository repository, IOptions<DungeonSessionOptions> options) =>
            Handle(characterId, http, pool, repository, options, Action.Invite, selection.Id));
        group.MapPost("/accept", (Guid characterId, Selection selection, HttpContext http, TownChannelPool pool,
            IGameRepository repository, IOptions<DungeonSessionOptions> options) =>
            Handle(characterId, http, pool, repository, options, Action.Accept, selection.Id));
    }

    private static async Task<IResult> Handle(Guid characterId, HttpContext http, TownChannelPool pool,
        IGameRepository repository, IOptions<DungeonSessionOptions> options, Action action, Guid id = default)
    {
        http.Response.Headers.CacheControl = "no-store";
        var principal = http.GetProjectRpgPrincipal();
        var ct = http.RequestAborted;
        if (principal.Kind != PrincipalKind.Player || principal.SteamId == null
            || await repository.GetCharacterOwnerAsync(characterId, ct) != principal.SteamId)
            return Results.StatusCode(403);
        if (action is (Action.Invite or Action.Accept) && id == Guid.Empty) return Results.BadRequest();
        return await pool.PartyAsync(characterId, principal.SteamId, action, id, repository,
            Math.Clamp(options.Value.MaxPartySize, 1, 8), ct);
    }
}
