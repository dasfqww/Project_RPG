#pragma once

#include "CoreMinimal.h"
#include "RPGSkyClock.generated.h"

/** A single clock sample can be evaluated at any synchronized server time, including on a late join. */
USTRUCT()
struct RPGDYNAMICSKY_API FRPGSkyClock
{
	GENERATED_BODY()

	UPROPERTY()
	double AnchorHour = 0.0;

	UPROPERTY()
	double AnchorServerSeconds = -1.0;

	/** Zero holds the clock at AnchorHour. */
	UPROPERTY()
	double CycleSeconds = 0.0;

	static double WrapHours(double Hours);
	double HourAt(double ServerSeconds) const;
};
