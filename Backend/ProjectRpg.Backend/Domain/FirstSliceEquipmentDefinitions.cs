namespace ProjectRpg.Backend.Domain;

public sealed record FirstSliceEquipmentDefinition(
    string DefinitionName, FirstSliceEquipmentModel Model, FirstSliceEquipmentSlot Slot, bool IsTarget = false)
{
    public int EquipmentSlotIndex => Slot switch
    {
        FirstSliceEquipmentSlot.Weapon => 9,
        FirstSliceEquipmentSlot.Chest => 1,
        FirstSliceEquipmentSlot.Gloves => 4,
        _ => throw new InvalidOperationException("Unsupported equipment slot.")
    };
}

/// <summary>Exact authored identities, not prefix/category inference or legacy migration.</summary>
public static class FirstSliceEquipmentDefinitions
{
    public const string DefinitionType = "RPGItemDefinition";
    public const int DefinitionVersion = 1;
    public const string OreDefinitionName = "GameItem.Material.Progression.Ore";
    public const int OreMaximumStackSize = 999;
    public const string TokenDefinitionName = "GameItem.Material.Progression.Token";
    public const int TokenMaximumStackSize = 999;

    public static IReadOnlyList<FirstSliceEquipmentDefinition> All { get; } = Array.AsReadOnly(
        new FirstSliceEquipmentDefinition[]
        {
            new("GameItem.Equipment.Progression.Starter.GreatSword", FirstSliceEquipmentModel.StarterGreatSword, FirstSliceEquipmentSlot.Weapon),
            new("GameItem.Equipment.Progression.Starter.Chest", FirstSliceEquipmentModel.StarterChest, FirstSliceEquipmentSlot.Chest),
            new("GameItem.Equipment.Progression.Starter.Gloves", FirstSliceEquipmentModel.StarterGloves, FirstSliceEquipmentSlot.Gloves),
            new("GameItem.Equipment.Weapon.Bow", FirstSliceEquipmentModel.StarterBow, FirstSliceEquipmentSlot.Weapon),
            new("GameItem.Equipment.Weapon.SpearShield", FirstSliceEquipmentModel.StarterSpearShield, FirstSliceEquipmentSlot.Weapon),
            new("GameItem.Equipment.Weapon.Staff", FirstSliceEquipmentModel.StarterStaff, FirstSliceEquipmentSlot.Weapon),
            new("GameItem.Equipment.Progression.Target.EnduranceGreatSword", FirstSliceEquipmentModel.EnduranceGreatSword, FirstSliceEquipmentSlot.Weapon, IsTarget: true),
            new("GameItem.Equipment.Progression.Target.CirculationGreatSword", FirstSliceEquipmentModel.CirculationGreatSword, FirstSliceEquipmentSlot.Weapon, IsTarget: true),
            new("GameItem.Equipment.Progression.Target.Chest", FirstSliceEquipmentModel.TargetChest, FirstSliceEquipmentSlot.Chest, IsTarget: true),
            new("GameItem.Equipment.Progression.Target.Gloves", FirstSliceEquipmentModel.TargetGloves, FirstSliceEquipmentSlot.Gloves, IsTarget: true)
        });

    private static readonly Dictionary<FirstSliceEquipmentModel, FirstSliceEquipmentDefinition> ByModel =
        All.ToDictionary(entry => entry.Model);

    public static FirstSliceEquipmentDefinition ForModel(FirstSliceEquipmentModel model) =>
        ByModel.TryGetValue(model, out var definition) ? definition
            : throw new EquipmentProgressionRuleException("unsupported_equipment_model");

    public static bool TryResolve(string definitionType, string definitionName, int definitionVersion,
        out FirstSliceEquipmentDefinition definition)
    {
        definition = null!;
        if (definitionType != DefinitionType || definitionVersion != DefinitionVersion) return false;
        FirstSliceEquipmentDefinition? found = All.FirstOrDefault(entry => entry.DefinitionName == definitionName);
        if (found is null) return false;
        definition = found;
        return true;
    }
}
