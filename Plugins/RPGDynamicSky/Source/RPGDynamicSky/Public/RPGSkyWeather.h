#pragma once

#include "CoreMinimal.h"
#include "RPGSkyWeather.generated.h"

UENUM(BlueprintType)
enum class ERPGSkyWeather : uint8
{
	Clear,
	Overcast
};

/** The server replicates transition boundaries. Clients sample the blend using GameState's server time. */
USTRUCT()
struct RPGDYNAMICSKY_API FRPGSkyWeatherTransition
{
	GENERATED_BODY()

	UPROPERTY()
	float StartAmount = 0.0f;

	UPROPERTY()
	ERPGSkyWeather Target = ERPGSkyWeather::Clear;

	UPROPERTY()
	double StartServerSeconds = -1.0;

	UPROPERTY()
	float DurationSeconds = 0.0f;

	static float AmountFor(ERPGSkyWeather Preset) { return Preset == ERPGSkyWeather::Overcast ? 1.0f : 0.0f; }
	float AmountAt(double ServerSeconds) const;
	bool IsActiveAt(double ServerSeconds) const;
};
