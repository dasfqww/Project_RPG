#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RPGSkyClock.h"
#include "RPGSkyLightningComponent.h"
#include "RPGSkyWeather.h"
#include "RPGDynamicSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class URPGSkyRainComponent;
class URPGSkySnowComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UVolumetricCloudComponent;

/** Place one in the persistent level. Rotate the actor in yaw to orient the sun's path. */
UCLASS(Blueprintable, ClassGroup=(Environment), meta=(DisplayName="RPG Dynamic Sky"))
class RPGDYNAMICSKY_API ARPGDynamicSky : public AActor
{
	GENERATED_BODY()

public:
	ARPGDynamicSky();

	/** Start hour, or phase offset from the Unix epoch when aligning levels to UTC. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Clock", meta=(ClampMin="0", ClampMax="24"))
	double InitialHour = 9.0;

	/** Initial duration in world-time minutes for one full day/night cycle. Zero selects a fixed sky. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Clock", meta=(ClampMin="0", Units="min"))
	float DayLengthMinutes = 30.0f;

	/** Align separately started servers to the same phase at level entry, using their system UTC clock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Clock")
	bool bAlignStartToUtc = false;

	/** Tilt the orbit north or south. At zero the noon sun passes directly overhead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Lighting", meta=(ClampMin="-85", ClampMax="85", Units="deg"))
	float OrbitTiltDegrees = 32.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Lighting", meta=(ClampMin="0", Units="lux"))
	float SunIntensity = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Lighting", meta=(ClampMin="0", Units="lux"))
	float MoonIntensity = 0.12f;

	/** Weather at the start of play. Clear uses the level's authored clouds and fog. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather")
	ERPGSkyWeather InitialWeather = ERPGSkyWeather::Clear;

	/** Snow intensity used by Initial Weather and Set Weather (Snow). Zero selects dry overcast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="0", ClampMax="1"))
	float DefaultSnowfallIntensity = 1.0f;

	/** World seconds from bare ground to full cover at maximum snowfall. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="1", Units="s"))
	float SnowBuildUpSeconds = 60.0f;

	/** World seconds for a full layer to melt after snowfall stops. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="1", Units="s"))
	float SnowMeltSeconds = 120.0f;

	/** Added to the cloud material's Cloud_GlobalCoverage at full overcast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="0", UIMax="2"))
	float OvercastCoverageIncrease = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="0", ClampMax="1"))
	float OvercastDirectLightScale = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky|Weather", meta=(ClampMin="0", UIMax="0.05"))
	float OvercastFogDensityIncrease = 0.02f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<UDirectionalLightComponent> Moon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<UVolumetricCloudComponent> Clouds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;

	/** Low-priority exposure compensation, blended in after sunset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<UPostProcessComponent> NightExposure;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<URPGSkyRainComponent> Rain;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<URPGSkyLightningComponent> Lightning;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky|Components")
	TObjectPtr<URPGSkySnowComponent> Snow;

	UFUNCTION(BlueprintPure, Category="Sky|Clock")
	double GetTimeOfDayHours() const;

	UFUNCTION(BlueprintPure, Category="Sky|Clock")
	float GetCurrentDayLengthMinutes() const;

	/** Wraps hours through midnight, preserving the current cycle duration. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Sky|Clock")
	void SetTimeOfDayHours(double Hours);

	/** Change speed without jumping in time. Pass zero to pause, or a positive duration to resume. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Sky|Clock")
	void SetDayLengthMinutes(float Minutes);

	/** Start or reverse a transition in world-time seconds. Zero applies the preset immediately. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Sky|Weather")
	void SetWeather(ERPGSkyWeather Preset, float TransitionSeconds = 8.0f);

	/** Trigger a weather flash at a world-space cloud position, followed by thunder at the listener. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Sky|Weather")
	void TriggerLightningAtLocation(FVector CloudLocation, bool bShowBolt = true);

	/** Change snowfall and deposition together (0..1). Zero stops snowfall under overcast skies. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Sky|Weather")
	void SetSnowfallIntensity(UPARAM(meta=(ClampMin="0", ClampMax="1")) float Intensity, float TransitionSeconds = 8.0f);

	/** Current weather blend, from clear (0) to overcast (1). */
	UFUNCTION(BlueprintPure, Category="Sky|Weather")
	float GetOvercastAmount() const;

	/** Current precipitation intensity, from dry (0) to full rainfall (1). */
	UFUNCTION(BlueprintPure, Category="Sky|Weather")
	float GetRainAmount() const;

	UFUNCTION(BlueprintPure, Category="Sky|Weather")
	float GetSnowAmount() const;

	UFUNCTION(BlueprintPure, Category="Sky|Weather")
	float GetSnowCover() const;

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient, ReplicatedUsing=OnRep_Clock)
	FRPGSkyClock Clock;

	UPROPERTY(Transient, ReplicatedUsing=OnRep_Weather)
	FRPGSkyWeatherTransition Weather;

	UPROPERTY(Transient, ReplicatedUsing=OnRep_Lightning)
	TArray<FRPGSkyLightningStrike> RecentLightning;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ClearCloudMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WeatherCloudMaterial;

	float ClearCloudCoverage = 0.0f;
	float ClearFogDensity = 0.0f;
	float ClearSunShadowAmount = 1.0f;
	float ClearMoonShadowAmount = 1.0f;
	float LastAppliedOvercast = 0.0f;
	FTimerHandle WeatherCompletionTimer;
	FTimerHandle LightningTimer;

	UFUNCTION()
	void OnRep_Clock();

	UFUNCTION()
	void OnRep_Weather();

	UFUNCTION()
	void OnRep_Lightning();

	double GetServerSeconds() const;
	float GetOvercastAmountAt(double ServerSeconds) const;
	float GetRainAmountAt(double ServerSeconds) const;
	void InitializeWeatherIfNeeded(double Now);
	void SetWeatherTarget(ERPGSkyWeather Preset, float TransitionSeconds, float SnowIntensity);
	void ScheduleWeatherCompletion(double ServerSeconds);
	void FinishWeatherTransition();
	void UpdateLightningSchedule();
	void TryRainLightning();
	void InitializeClockIfNeeded(double ServerSeconds);
	void SetClock(double Hour, double ServerSeconds, double CycleSeconds);
	void RefreshPresentation();
	void ApplyLighting(double Hour, float Overcast, float Flash = 0.0f);
	void ApplyWeatherOverrides(float Overcast);
};
