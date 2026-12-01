#pragma once

#include "UI/Inventory/Projection/RPGItemTooltipFormatter.h"

class UWidget;

namespace RPGItemRarityTooltip
{
	void Apply(UWidget& Host, const FRPGItemTooltipContent& Content, const FText& Actions = FText::GetEmpty(),
		const FText& Status = FText::GetEmpty());
}
