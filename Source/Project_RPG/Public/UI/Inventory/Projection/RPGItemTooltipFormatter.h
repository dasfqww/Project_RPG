#pragma once

#include "CoreMinimal.h"
#include "Item/RPGInventoryTypes.h"
#include "UObject/SoftObjectPtr.h"

struct FRPGInventoryProjectionEntry;
class UTexture2D;

struct PROJECT_RPG_API FRPGItemTooltipSections
{
	FText Attributes;
	FText Enhancement;
	FText Effects;
	FText Conditions;

	FText ToText() const
	{
		TArray<FText> Lines;
		for (const FText* Part : {&Attributes, &Enhancement, &Effects, &Conditions})
		{
			if (!Part->IsEmpty()) Lines.Add(*Part);
		}
		return FText::Join(FText::FromString(TEXT("\n")), Lines);
	}
};

struct FRPGItemTooltipContent
{
	FText Name;
	FText Type;
	FText Description;
	TSoftObjectPtr<UTexture2D> Icon;
	ERPGItemRarity Rarity = ERPGItemRarity::Unknown;
	FRPGItemTooltipSections Sections;
};

/** Read-only formatting of owner-visible item data; no assets, RPCs or gameplay policy. */
class PROJECT_RPG_API FRPGItemTooltipFormatter final
{
public:
	/** Zero means the matching definition's stack limit is unavailable. */
	static FRPGItemTooltipSections BuildSections(const FRPGInventoryProjectionEntry& Entry,
		int32 MaximumStackSize = 0);
	static FText JoinDetails(const FText& DisplayName, const FText& Description,
		const FText& InstanceDetails);
};
