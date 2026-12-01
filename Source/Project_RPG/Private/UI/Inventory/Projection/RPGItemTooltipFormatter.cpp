#include "UI/Inventory/Projection/RPGItemTooltipFormatter.h"

#include "Item/Equipment/RPGEquipmentProgressionRules.h"
#include "Item/Projection/RPGInventoryProjectionTypes.h"

FRPGItemTooltipSections FRPGItemTooltipFormatter::BuildSections(
	const FRPGInventoryProjectionEntry& Entry, const int32 MaximumStackSize)
{
	FRPGItemTooltipSections Sections;
	if (!Entry.GetItemId().IsValid()) return Sections;

	TArray<FText> Lines;
	Lines.Add(MaximumStackSize > 1
		? FText::Format(NSLOCTEXT("RPGItemUI", "TooltipQuantityWithLimit", "Quantity: {0} / {1}"),
			FText::AsNumber(Entry.GetQuantity()), FText::AsNumber(MaximumStackSize))
		: FText::Format(NSLOCTEXT("RPGItemUI", "TooltipQuantity", "Quantity: {0}"),
			FText::AsNumber(Entry.GetQuantity())));

	FText Binding;
	switch (Entry.GetBindState())
	{
	case ERPGItemBindState::Unbound:
		Binding = NSLOCTEXT("RPGItemUI", "BindingUnbound", "Unbound");
		break;
	case ERPGItemBindState::BindOnEquip:
		Binding = NSLOCTEXT("RPGItemUI", "BindingOnEquip", "Binds on equip");
		break;
	case ERPGItemBindState::CharacterBound:
		Binding = NSLOCTEXT("RPGItemUI", "BindingCharacter", "Character-bound");
		break;
	case ERPGItemBindState::AccountBound:
		Binding = NSLOCTEXT("RPGItemUI", "BindingAccount", "Account-bound");
		break;
	default:
		Binding = NSLOCTEXT("RPGItemUI", "BindingUnknown", "Unknown");
		break;
	}
	Lines.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipBinding", "Binding: {0}"), Binding));
	if (Entry.GetBindState() == ERPGItemBindState::CharacterBound || Entry.GetBindState() == ERPGItemBindState::AccountBound)
	{
		Lines.Add(NSLOCTEXT("RPGItemUI", "TooltipBoundTradeRestriction", "Cannot trade while bound"));
	}
	TArray<FText> Attributes;
	TArray<FText> Effects;
	const FRPGEquipmentProgressionState& Growth = Entry.GetEquipmentProgression();
	if (Growth.IsSet() && Growth.IsValid())
	{
		Sections.Enhancement = FText::Format(NSLOCTEXT("RPGItemUI", "TooltipEquipmentProgression", "Enhancement: +{0}"),
			FText::AsNumber(Growth.Level));
		FRPGEquipmentProgressionContribution Contribution;
		const int32 Slot = Entry.GetSlotIndex();
		const bool bHasPreview = Entry.GetContainerType() == ERPGItemContainerType::Equipment
			? Slot >= 0 && Slot <= MAX_uint8 && RPGEquipmentProgression::TryCalculate(Entry.GetDefinitionId(),
				Entry.GetDefinitionVersion(), static_cast<EEquipmentSlotType>(Slot), Growth, Contribution)
			: RPGEquipmentProgression::TryPreview(Entry.GetDefinitionId(), Entry.GetDefinitionVersion(), Growth, Contribution);
		if (bHasPreview && Contribution.Attack != 0.f)
		{
			Attributes.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipItemAttack", "Attack: {0}"),
				FText::AsNumber(Contribution.Attack)));
		}
		if (bHasPreview && Contribution.MaximumHealth != 0.f)
		{
			Attributes.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipItemHealth", "Max health: {0}"),
				FText::AsNumber(Contribution.MaximumHealth)));
		}
		if (bHasPreview && Contribution.CooldownReductionPercent > 0.f)
		{
			Effects.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipCooldownReduction", "Cooldown reduction +{0}%"),
				FText::AsNumber(Contribution.CooldownReductionPercent)));
		}
		if (bHasPreview && Contribution.DamageReductionPercent > 0.f)
		{
			Effects.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipDamageReduction", "Damage reduction +{0}%"),
				FText::AsNumber(Contribution.DamageReductionPercent)));
		}
	}
	if (Entry.IsLocked())
	{
		Lines.Add(NSLOCTEXT("RPGItemUI", "TooltipLocked", "Locked: item actions unavailable"));
	}
	const FRPGItemDurability& Durability = Entry.GetDurability();
	if (Durability.IsTracked())
	{
		Lines.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipDurability", "Durability: {0} / {1}"),
			FText::AsNumber(Durability.Current), FText::AsNumber(Durability.Maximum)));
	}
	if (Entry.GetExpiresAtUtc().GetTicks() > 0)
	{
		// Display the server timestamp, not a local-clock eligibility decision or countdown.
		Lines.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipExpiryUtc", "Expires (UTC): {0}"),
			FText::FromString(Entry.GetExpiresAtUtc().ToIso8601())));
	}

	TArray<FRPGItemStatValue> Stats = Entry.GetRolledStats();
	Stats.Sort([](const FRPGItemStatValue& Left, const FRPGItemStatValue& Right)
		{ return Left.StatTag.ToString() < Right.StatTag.ToString(); });
	TArray<FText> StatLines;
	FNumberFormattingOptions NumberFormat;
	NumberFormat.SetUseGrouping(false).SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(6);
	for (const FRPGItemStatValue& Stat : Stats)
	{
		if (!Stat.StatTag.IsValid() || !FMath::IsFinite(Stat.Value)) continue;
		// Keep the full option identity and authored value. Tags alone do not say
		// whether a value is a percentage, flat bonus, multiplier or derived stat.
		StatLines.Add(FText::Format(NSLOCTEXT("RPGItemUI", "TooltipRolledStat", "{0}: {1}"),
			FText::FromName(Stat.StatTag.GetTagName()), FText::AsNumber(Stat.Value, &NumberFormat)));
	}
	if (!StatLines.IsEmpty())
	{
		Attributes.Add(NSLOCTEXT("RPGItemUI", "TooltipRolledStats", "Item options:"));
		Attributes.Append(StatLines);
	}
	const FText Newline = FText::FromString(TEXT("\n"));
	Sections.Attributes = FText::Join(Newline, Attributes);
	Sections.Effects = FText::Join(Newline, Effects);
	Sections.Conditions = FText::Join(Newline, Lines);
	return Sections;
}

FText FRPGItemTooltipFormatter::JoinDetails(const FText& DisplayName,
	const FText& Description, const FText& InstanceDetails)
{
	TArray<FText> Sections;
	if (!DisplayName.IsEmpty()) Sections.Add(DisplayName);
	if (!Description.IsEmpty()) Sections.Add(Description);
	if (!InstanceDetails.IsEmpty()) Sections.Add(InstanceDetails);
	if (Sections.IsEmpty()) return FText::GetEmpty();
	return FText::Join(FText::FromString(TEXT("\n\n")), Sections);
}
