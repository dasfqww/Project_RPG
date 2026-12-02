#pragma once

#include "Components/ActorComponent.h"
#include "Engine/BlendableInterface.h"
#include "Engine/Scene.h"
#include "Interfaces/Interface_PostProcessVolume.h"
#include "RPGSkyRainComponent.generated.h"

class APlayerController;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;

/** Adds depth-tested rain to each exposed gameplay camera. */
UCLASS(ClassGroup=(Environment), meta=(DisplayName="Sky Rain"))
class RPGDYNAMICSKY_API URPGSkyRainComponent : public UActorComponent, public IInterface_PostProcessVolume, public IBlendableInterface
{
	GENERATED_BODY()

public:
	URPGSkyRainComponent();

	/** Distance to check above each camera for cover. Zero allows rain everywhere. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain", meta=(ClampMin="0", Units="cm"))
	float ShelterTraceHeight = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain")
	TEnumAsByte<ECollisionChannel> ShelterTraceChannel = ECC_Visibility;

	/** Loop played on the local effects mix while it rains. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain|Audio")
	TSoftObjectPtr<USoundBase> RainLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain|Audio", meta=(ClampMin="0", ClampMax="1"))
	float RainVolume = 0.65f;

	/** Fraction of the outdoor volume heard beneath cover. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rain|Audio", meta=(ClampMin="0", ClampMax="1"))
	float ShelteredVolumeMultiplier = 0.3f;

	void SetRainAmount(float Amount);
	virtual void OverrideBlendableSettings(FSceneView& View, float Weight) const override;
	virtual FPostProcessVolumeProperties GetProperties() const override;
	virtual bool EncompassesPoint(FVector Point, float SphereRadius, float* OutDistanceToPoint) override;
#if DEBUG_POST_PROCESS_VOLUME_ENABLE
	virtual FString GetDebugName() const override { return GetName(); }
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> RainMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RainInstance;

	UPROPERTY(Transient)
	FPostProcessSettings Settings;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RainAudio;

	float RainWeight = 0.0f;
	float ListenerExposure = 1.0f;
	bool IsSheltered(const FVector& Location, const APlayerController* Controller) const;

	struct FShelterSample
	{
		FVector Location = FVector::ZeroVector;
		double LastTrace = -1.0;
		double LastView = 0.0;
		float Exposure = 1.0f;
		bool bCovered = false;
	};
	mutable TMap<int32, FShelterSample> CameraShelters;
};
