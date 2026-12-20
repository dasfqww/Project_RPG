namespace ProjectRpg.Backend.Domain;

/// <summary>Explicit +0 first-slice creation recipe; never migrates existing items.</summary>
public static class FirstSliceStarterEquipment
{
    public static IReadOnlyList<ItemRecord> Create(Guid characterId) =>
        Create(characterId, FirstSliceEquipmentModel.StarterGreatSword);

    public static IReadOnlyList<ItemRecord> CreateBowArcher(Guid characterId) =>
        Create(characterId, FirstSliceEquipmentModel.StarterBow);

    public static IReadOnlyList<ItemRecord> CreateSpearShieldKnight(Guid characterId) =>
        Create(characterId, FirstSliceEquipmentModel.StarterSpearShield);

    public static IReadOnlyList<ItemRecord> CreateElementalist(Guid characterId) =>
        Create(characterId, FirstSliceEquipmentModel.StarterStaff);

    private static IReadOnlyList<ItemRecord> Create(Guid characterId, FirstSliceEquipmentModel weapon)
    {
        if (characterId == Guid.Empty) throw new ArgumentException("A starter requires a character ID.", nameof(characterId));
        ItemOwnerRef owner = new(ItemOwnerType.Character, characterId.ToString("D"));
        FirstSliceEquipmentModel[] models = [weapon, FirstSliceEquipmentModel.StarterChest, FirstSliceEquipmentModel.StarterGloves];
        List<ItemRecord> records = [];
        foreach (FirstSliceEquipmentModel model in models)
        {
            FirstSliceEquipmentDefinition definition = FirstSliceEquipmentDefinitions.ForModel(model);
            if (definition.IsTarget) throw new InvalidOperationException("Target gear cannot be granted at creation.");
            ItemRecord item = new(FirstSliceEquipmentDefinitions.DefinitionType, definition.DefinitionName,
                FirstSliceEquipmentDefinitions.DefinitionVersion, owner,
                new(ItemContainerType.Equipment, owner.OwnerId, definition.EquipmentSlotIndex),
                new(Guid.NewGuid(), 0, 1, [], [], FirstSliceEquipmentProgression.Create()), 1,
                ItemLifecycleState.Active, new(ItemBindState.CharacterBound, new(0, 0), null, "CharacterCreation", false));
            if (!ItemRecordRules.TryValidateRecord(item, out string error))
                throw new InvalidOperationException("Invalid first-slice starter: " + error);
            records.Add(item);
        }
        return records.AsReadOnly();
    }
}
