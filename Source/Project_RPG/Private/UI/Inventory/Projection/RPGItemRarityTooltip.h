#pragma once

#include "Item/RPGInventoryTypes.h"

class UWidget;

namespace RPGItemRarityTooltip
{
	void Apply(UWidget& Host, ERPGItemRarity Rarity, const FText& Details);
}
