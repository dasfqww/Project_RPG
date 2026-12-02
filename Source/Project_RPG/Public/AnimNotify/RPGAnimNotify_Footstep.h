#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Engine/DataAsset.h"
#include "Chaos/ChaosEngineInterface.h"
#include "RPGAnimNotify_Footstep.generated.h"

class USoundBase;
class USoundAttenuation;
class USoundConcurrency;
class ACharacter;
struct FHitResult;

USTRUCT(BlueprintType)
struct FRPGFootstepSurfaceSounds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TArray<TObjectPtr<USoundBase>> Variants;
};

/** Shared by all player locomotion sequences so surface audio can be tuned in one place. */
UCLASS(BlueprintType)
class PROJECT_RPG_API URPGFootstepAudioData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Footstep")
	TObjectPtr<USoundBase> DefaultSound;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TMap<TEnumAsByte<EPhysicalSurface>, FRPGFootstepSurfaceSounds> SurfaceSounds;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TObjectPtr<USoundConcurrency> Concurrency;

	USoundBase* ResolveSound(EPhysicalSurface Surface) const;
};

/** Cosmetic, local foot contact. The same animation drives the owner and simulated proxies. */
UCLASS(meta = (DisplayName = "RPG Footstep"))
class PROJECT_RPG_API URPGAnimNotify_Footstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual FString GetNotifyName_Implementation() const override;
	virtual float GetDefaultTriggerWeightThreshold_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	static bool FindContact(const ACharacter& Character, const FVector& Foot, FHitResult& Hit);
	static EPhysicalSurface ResolveContactSurface(const FHitResult& Hit);

	UPROPERTY(EditAnywhere, Category = "Footstep")
	FName FootBone = TEXT("foot_l");

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TObjectPtr<URPGFootstepAudioData> AudioData;
};
