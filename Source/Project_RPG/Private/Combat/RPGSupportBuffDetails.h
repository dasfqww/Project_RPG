#pragma once

#include "GameplayTagContainer.h"

namespace RPGSupportBuff
{
	inline constexpr int32 AttackSpeedPercent = 6;
	inline constexpr int32 MoveSpeedPercent = 8;
	inline constexpr int32 DefensePercent = 15;
	inline constexpr int32 AttackPercent = 4;
	inline constexpr int32 CriticalPoints = 2;
	inline constexpr uint8 MaxValorStacks = 2;

	/** Supplemental text for installed skill tables, including packages authored before party buffs. */
	FText DescribeSkill(FGameplayTag Skill);
}
