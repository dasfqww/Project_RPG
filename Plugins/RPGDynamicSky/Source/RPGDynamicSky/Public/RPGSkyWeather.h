#pragma once

#include "CoreMinimal.h"
#include "RPGSkyWeather.generated.h"

UENUM(BlueprintType)
enum class ERPGSkyWeather : uint8
{
	Clear,
	Overcast,
	Rain,
	Snow
};

/** The server replicates transition boundaries. Clients sample the blend using GameState's server time. */
USTRUCT()
struct RPGDYNAMICSKY_API FRPGSkyWeatherTransition
{
	GENERATED_BODY()

	UPROPERTY()
	float StartAmount = 0.0f;

	UPROPERTY()
	float StartRainAmount = 0.0f;

	UPROPERTY()
	float StartSnowAmount = 0.0f;

	UPROPERTY()
	float StartSnowCover = 0.0f;

	UPROPERTY()
	float BuildUpSeconds = 60.0f;

	UPROPERTY()
	float MeltSeconds = 120.0f;

	/** Fraction of full snowfall for the Snow preset. */
	UPROPERTY()
	float SnowIntensity = 1.0f;

	UPROPERTY()
	ERPGSkyWeather Target = ERPGSkyWeather::Clear;

	UPROPERTY()
	double StartServerSeconds = -1.0;

	UPROPERTY()
	float DurationSeconds = 0.0f;

	static float AmountFor(ERPGSkyWeather Preset) { return Preset == ERPGSkyWeather::Clear ? 0.0f : 1.0f; }
	static float RainFor(ERPGSkyWeather Preset) { return Preset == ERPGSkyWeather::Rain ? 1.0f : 0.0f; }
	static float SnowFor(ERPGSkyWeather Preset, float Intensity = 1.0f)
	{
		return Preset == ERPGSkyWeather::Snow && FMath::IsFinite(Intensity) ? FMath::Clamp(Intensity, 0.0f, 1.0f) : 0.0f;
	}
	float AmountAt(double ServerSeconds) const;
	float RainAt(double ServerSeconds) const;
	float SnowAt(double ServerSeconds) const;
	float SnowCoverAt(double ServerSeconds) const;
	void Retarget(ERPGSkyWeather Preset, float Seconds, double Now, float NewCoverChangeSeconds, float NewSnowIntensity = 1.0f);
	void Finish();
	bool IsActiveAt(double ServerSeconds) const;

private:
	float BlendAt(double ServerSeconds) const;
};
