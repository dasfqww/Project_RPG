#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RPGSkyClock.h"
#include "RPGDynamicSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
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

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient, ReplicatedUsing=OnRep_Clock)
	FRPGSkyClock Clock;

	UFUNCTION()
	void OnRep_Clock();

	double GetServerSeconds() const;
	void InitializeClockIfNeeded(double ServerSeconds);
	void SetClock(double Hour, double ServerSeconds, double CycleSeconds);
	void RefreshClockPresentation();
	void ApplyLighting(double Hour);
};
