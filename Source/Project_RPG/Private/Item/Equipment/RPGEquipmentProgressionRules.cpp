#include "Item/Equipment/RPGEquipmentProgressionRules.h"

TConstArrayView<RPGEquipmentProgression::FRecipe> RPGEquipmentProgression::GetRecipes()
{
	static constexpr FRecipe Recipes[] = {
		{TEXT("GameItem.Equipment.Progression.Starter.GreatSword"), TEXT("시작 대검"), EEquipmentSlotType::Weapon_Primary_R, false, 0, 0, 3, 0},
		{TEXT("GameItem.Equipment.Weapon.Bow"), TEXT("시작 활"), EEquipmentSlotType::Weapon_Primary_R, false, 0, 0, 3, 0},
		{TEXT("GameItem.Equipment.Weapon.SpearShield"), TEXT("시작 창방패"), EEquipmentSlotType::Weapon_Primary_R, false, 0, 0, 3, 0},
		{TEXT("GameItem.Equipment.Weapon.Staff"), TEXT("시작 지팡이"), EEquipmentSlotType::Weapon_Primary_R, false, 0, 0, 3, 0},
		{TEXT("GameItem.Equipment.Progression.Starter.Chest"), TEXT("시작 상의"), EEquipmentSlotType::Chest, false, 0, 0, 0, 40},
		{TEXT("GameItem.Equipment.Progression.Starter.Gloves"), TEXT("시작 장갑"), EEquipmentSlotType::Hands, false, 0, 0, 2, 0},
		{TEXT("GameItem.Equipment.Progression.Target.EnduranceGreatSword"), TEXT("인내 대검"), EEquipmentSlotType::Weapon_Primary_R, true, 10, 0, 3, 0},
		{TEXT("GameItem.Equipment.Progression.Target.CirculationGreatSword"), TEXT("순환 대검"), EEquipmentSlotType::Weapon_Primary_R, true, 10, 0, 3, 0},
		{TEXT("GameItem.Equipment.Progression.Target.Chest"), TEXT("목표 상의"), EEquipmentSlotType::Chest, true, 0, 100, 0, 40, 0, 5},
		{TEXT("GameItem.Equipment.Progression.Target.Gloves"), TEXT("목표 장갑"), EEquipmentSlotType::Hands, true, 4, 0, 2, 0, 5, 0}
	};
	return MakeArrayView(Recipes);
}

const RPGEquipmentProgression::FRecipe* RPGEquipmentProgression::FindRecipe(const FString& DefinitionName)
{
	for (const FRecipe& Recipe : GetRecipes())
		if (DefinitionName.Equals(Recipe.Name, ESearchCase::CaseSensitive)) return &Recipe;
	return nullptr;
}

namespace
{
bool TryResolveContribution(const FPrimaryAssetId& Definition, const int32 Version,
	const TOptional<EEquipmentSlotType> Slot, const FRPGEquipmentProgressionState& Growth,
	FRPGEquipmentProgressionContribution& Out)
{
	Out = {};
	if (!Growth.IsSet()) return true;
	if (!Growth.IsValid() || Definition.PrimaryAssetType != FPrimaryAssetType(TEXT("RPGItemDefinition"))
		|| Version != 1) return false;
	const auto* Recipe = RPGEquipmentProgression::FindRecipe(Definition.PrimaryAssetName.ToString());
	if (!Recipe || (Slot.IsSet() && Slot.GetValue() != Recipe->Slot)) return false;
	Out.Attack = Recipe->Attack + Recipe->AttackStep * Growth.Level;
	Out.MaximumHealth = Recipe->Health + Recipe->HealthStep * Growth.Level;
	Out.CooldownReductionPercent = Recipe->CooldownReductionPercent;
	Out.DamageReductionPercent = Recipe->DamageReductionPercent;
	return true;
}
}

bool RPGEquipmentProgression::TryCalculate(const FPrimaryAssetId& Definition, const int32 Version,
	const EEquipmentSlotType Slot, const FRPGEquipmentProgressionState& Growth,
	FRPGEquipmentProgressionContribution& Out)
{
	return TryResolveContribution(Definition, Version, Slot, Growth, Out);
}

bool RPGEquipmentProgression::TryPreview(const FPrimaryAssetId& Definition, const int32 Version,
	const FRPGEquipmentProgressionState& Growth, FRPGEquipmentProgressionContribution& Out)
{
	return TryResolveContribution(Definition, Version, {}, Growth, Out);
}

bool RPGEquipmentProgression::TrySum(const TArray<FRPGEquipmentSnapshot>& Snapshots,
	const EEquipState ActiveState, FRPGEquipmentProgressionContribution& Out)
{
	Out = {};
	for (const FRPGEquipmentSnapshot& Snapshot : Snapshots)
	{
		FRPGEquipmentProgressionContribution Item;
		if (!TryCalculate(Snapshot.DefinitionId, Snapshot.DefinitionVersion, Snapshot.SlotType,
			Snapshot.EquipmentProgression, Item)) { Out = {}; return false; }
		// FirstSlice weapons occupy only the primary right slot; a stowed or
		// inactive weapon must not strengthen a secondary/unarmed attack.
		if (FRPGEquipmentSnapshot::IsWeaponSlot(Snapshot.SlotType)
			&& ActiveState != EEquipState::WeaponSet_Primary) continue;
		Out.Attack += Item.Attack;
		Out.MaximumHealth += Item.MaximumHealth;
		Out.CooldownReductionPercent += Item.CooldownReductionPercent;
		Out.DamageReductionPercent += Item.DamageReductionPercent;
	}
	return true;
}
