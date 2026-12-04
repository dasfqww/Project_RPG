#pragma once

#include "Components/ActorComponent.h"
#include "Math/Interval.h"
#include "RPGSkyLightningComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class USoundBase;

DECLARE_LOG_CATEGORY_EXTERN(LogRPGSkyLightning, Log, All);

/** A discharge in the sky actor's world-aligned coordinate system. All times are GameState server seconds. */
USTRUCT()
struct RPGDYNAMICSKY_API FRPGSkyLightningStrike
{
	GENERATED_BODY()

	UPROPERTY()
	double ServerSeconds = -1.0;

	UPROPERTY()
	FVector Offset = FVector::ZeroVector;

	UPROPERTY()
	uint8 Pattern = 0;

	UPROPERTY()
	bool bShowBolt = true;

	static constexpr double FlashDuration = 0.52;
	static constexpr double SoundSpeedCmPerSecond = 34300.0;
	static constexpr double HearingRadius = 400000.0;
	static constexpr double ArrivalGrace = 0.4;
	static constexpr double Lifetime = HearingRadius / SoundSpeedCmPerSecond + ArrivalGrace;

	float FlashAt(double Now) const;
	double ThunderArrival(double DistanceCm) const { return ServerSeconds + DistanceCm / SoundSpeedCmPerSecond; }
};

/** Presents replicated discharges in the local world. The sky actor drives it even when the day/night clock is paused. */
UCLASS(ClassGroup=(Environment), meta=(DisplayName="Sky Lightning"))
class RPGDYNAMICSKY_API URPGSkyLightningComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URPGSkyLightningComponent();

	/** Random interval in world seconds between strike opportunities. Each one's probability is the current rainfall. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lightning", meta=(ClampMin="1", Units="s"))
	FFloatInterval StrikeInterval = FFloatInterval(7.0f, 15.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lightning", meta=(ClampMin="0", ClampMax="2"))
	float FlashIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lightning|Audio")
	TSoftObjectPtr<USoundBase> ThunderSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lightning|Audio", meta=(ClampMin="0", ClampMax="2"))
	float ThunderVolume = 1.0f;

	void ReceiveStrikes(const TArray<FRPGSkyLightningStrike>& Strikes, double Now);
	float UpdatePresentation(double Now);
	bool HasPendingStrike() const { return Flash.ServerSeconds >= 0.0 || !PendingThunder.IsEmpty(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> BoltMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> FlashVolume;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoltInstance;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> LoadedThunder;

	double LastReceivedSeconds = -1.0;
	FRPGSkyLightningStrike Flash;
	TArray<FRPGSkyLightningStrike> PendingThunder;

	void PlaceBolt(const FRPGSkyLightningStrike& Strike);
	void UpdateThunder(double Now);
};
