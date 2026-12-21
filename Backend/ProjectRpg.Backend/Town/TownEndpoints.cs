using ProjectRpg.Backend.Api;
using ProjectRpg.Backend.Authentication;
using ProjectRpg.Backend.Contracts;
using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

namespace ProjectRpg.Backend.Town;

internal static class TownEndpoints
{
    internal const int MaximumItems = 500;
    private const int EquipmentSlots = 14; // EEquipmentSlotType::Count

    // A reconnect must load after any accepted mutation, even when the channel
    // vanishes mid-commit. Count waiting callers too, including cancellations.
    private sealed class CharacterGate(Guid characterId) : IDisposable
    {
        public readonly SemaphoreSlim Gate = new(1, 1);
        public int Users;

        public void Dispose()
        {
            Gate.Release();
            DropReference();
        }

        public void DropReference()
        {
            lock (Gates)
            {
                if (--Users != 0) return;
                Gates.Remove(characterId);
                Gate.Dispose();
            }
        }
    }

    private static readonly Dictionary<Guid, CharacterGate> Gates = [];

    internal static async Task<IDisposable> EnterCharacterAsync(Guid characterId, CancellationToken ct)
    {
        CharacterGate entry;
        lock (Gates)
        {
            if (!Gates.TryGetValue(characterId, out entry!)) Gates.Add(characterId, entry = new(characterId));
            entry.Users++;
        }
        try
        {
            await entry.Gate.WaitAsync(ct);
            return entry;
        }
        catch
        {
            entry.DropReference();
            throw;
        }
    }

    public static void MapTownChannels(this WebApplication app)
    {
        app.MapPost("/api/characters/{characterId:guid}/town", async (Guid characterId, string? destination, HttpContext http,
            ICharacterRepository repository, ICharacterProgressionRepository progression, IItemRepository items, TimeProvider clock,
            TownChannelPool pool, CancellationToken ct) =>
        {
            http.Response.Headers.CacheControl = "no-store";
            var principal = http.GetProjectRpgPrincipal();
            if (principal.Kind != PrincipalKind.Player || principal.SteamId == null) return Results.StatusCode(403);
            if (!pool.Enabled) return Results.StatusCode(503);
            var region = destination switch
            {
                null or "town" => TownChannelPool.Region.Town,
                "bellmarket" => TownChannelPool.Region.Bellmarket,
                "crownward" => TownChannelPool.Region.Crownward,
                _ => (TownChannelPool.Region?)null
            };
            if (region == null) return Results.BadRequest();
            var characters = await repository.GetCharactersAsync(principal.SteamId, ct);
            var character = characters.FirstOrDefault(c => c.CharacterId == characterId);
            if (character == null) return Results.StatusCode(403);
            var rosters = await repository.GetRostersAsync(principal.SteamId, ct);
            var roster = rosters.FirstOrDefault(r => r.RosterId == character.RosterId);
            if (roster == null) return Results.StatusCode(403);
            Task<IResult> pending;
            try
            {
                using var lease = await EnterCharacterAsync(characterId, ct);
                if (await pool.IsDungeonActiveAsync(characterId, principal.SteamId, ct))
                    return Results.Conflict(new { error = "active_dungeon_region_locked" });
                var state = await progression.LoadProgressionAsync(characterId, clock.GetUtcNow(), ct);
                if (state == null || state.CharacterId != characterId)
                    return Results.Conflict(new { error = "progression_not_initialized" });
                var owner = new ItemOwnerRef(ItemOwnerType.Character, characterId.ToString("D"));
                // Read one extra so a partial inventory can never become the in-game equipment snapshot.
                var records = await items.FindByOwnerAsync(owner, false, MaximumItems + 1, ct);
                if (records.Count > MaximumItems)
                    return Results.Conflict(new { error = "region_snapshot_too_large" });
                if (!ValidItems(owner, records))
                    return Results.Conflict(new { error = "invalid_region_items" });
                var snapshot = new LoadItemsResponse(records.Select(ItemApiContractMapper.ToContract).ToArray());
                ct.ThrowIfCancellationRequested();
                pending = pool.BeginAdmission(state, snapshot, principal.SteamId, character.Name, roster.WorldId, ct, region.Value);
            }
            catch (ProgressionConflictException error)
            {
                return Results.Conflict(new { error = error.Message });
            }
            return await pending;
        });
    }

    internal static bool ValidItems(ItemOwnerRef owner, IReadOnlyList<ItemRecord> records)
    {
        HashSet<Guid> ids = [];
        HashSet<ItemLocation> locations = [];
        foreach (var item in records)
        {
            if (item.Owner != owner || item.LifecycleState != ItemLifecycleState.Active || item.Revision <= 0
                || !ItemRecordRules.TryValidateRecord(item, out _) || !ids.Add(item.ItemId) || !locations.Add(item.Location))
                return false;
            var location = item.Location;
            if (location.ContainerType == ItemContainerType.Equipment)
            {
                if (location.ContainerId != owner.OwnerId || location.SlotIndex >= EquipmentSlots || item.State.Quantity != 1)
                    return false;
                // Even without a growth record, equipped items must match the installed definition.
                if (item.DefinitionVersion != FirstSliceEquipmentDefinitions.DefinitionVersion
                    && FirstSliceEquipmentDefinitions.TryResolve(item.DefinitionType, item.DefinitionName,
                        FirstSliceEquipmentDefinitions.DefinitionVersion, out _))
                    return false;
                if (item.State.EquipmentProgression is not null
                    && (!FirstSliceEquipmentDefinitions.TryResolve(item.DefinitionType, item.DefinitionName,
                        item.DefinitionVersion, out var definition) || location.SlotIndex != definition.EquipmentSlotIndex))
                    return false;
            }
            // Keep legacy tab placements readable. Current bag rules govern new destinations.
            if (location.ContainerType == ItemContainerType.Inventory
                && (location.ContainerId != owner.OwnerId || location.SlotIndex >= InventoryBagLayout.TotalSlots))
                return false;
        }
        return true;
    }
}
