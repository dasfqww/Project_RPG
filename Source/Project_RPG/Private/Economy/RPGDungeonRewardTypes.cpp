#include "Economy/RPGDungeonRewardTypes.h"

#include "Dom/JsonObject.h"
#include "Item/Equipment/RPGEquipmentProgressionRules.h"

bool FRPGDungeonItemReward::HasValidPersonalLootWeight() const
{
	return PersonalLootWeight >= 0 && PersonalLootWeight <= 10000
		&& (PersonalLootWeight == 0 || MaxStackSize > 0);
}

bool FRPGDungeonItemReward::WritePersonalLootWeight(FJsonObject& Object) const
{
	if (!HasValidPersonalLootWeight()) return false;
	if (PersonalLootWeight == 0) Object.RemoveField(TEXT("personalLootWeight"));
	else Object.SetNumberField(TEXT("personalLootWeight"), PersonalLootWeight);
	return true;
}

bool FRPGDungeonItemReward::HasValidPersonalLootPool(const TArray<FRPGDungeonItemReward>& Rewards)
{
	int32 TotalWeight = 0;
	for (const auto& Reward : Rewards)
	{
		if (!Reward.HasValidPersonalLootWeight()) return false;
		TotalWeight += Reward.PersonalLootWeight;
		if (TotalWeight > 10000) return false;
	}
	return true;
}

bool FRPGDungeonItemReward::HasValidEquipmentProgression() const
{
	if (!EquipmentProgression.IsSet()) return true;
	if (!EquipmentProgression.IsValid() || DefinitionVersion != 1 || Quantity != 1
		|| MaxStackSize != 1 || BindState != ERPGItemBindState::CharacterBound
		|| !DefinitionType.ToString().Equals(TEXT("RPGItemDefinition"), ESearchCase::CaseSensitive)) return false;

	return RPGEquipmentProgression::FindRecipe(DefinitionName.ToString()) != nullptr;
}

bool FRPGDungeonItemReward::WriteEquipmentProgression(FJsonObject& Object) const
{
	if (!HasValidEquipmentProgression()) return false;
	if (!EquipmentProgression.IsSet())
	{
		Object.RemoveField(TEXT("equipmentProgression"));
		return true;
	}
	TSharedRef<FJsonObject> Growth = MakeShared<FJsonObject>();
	Growth->SetStringField(TEXT("growthBandId"), EquipmentProgression.GrowthBandId);
	Growth->SetNumberField(TEXT("ruleVersion"), EquipmentProgression.RuleVersion);
	Growth->SetNumberField(TEXT("level"), EquipmentProgression.Level);
	Object.SetObjectField(TEXT("equipmentProgression"), Growth);
	return true;
}
