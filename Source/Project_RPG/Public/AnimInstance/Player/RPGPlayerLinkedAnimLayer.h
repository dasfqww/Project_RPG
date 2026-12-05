// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimInstance/RPGBaseAnimInstance.h"
#include "RPGPlayerLinkedAnimLayer.generated.h"

class URPGPlayerAnimInstance;
class UBlendSpace;

/**
 * 
 */
UCLASS()
class PROJECT_RPG_API URPGPlayerLinkedAnimLayer : public URPGBaseAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

	UFUNCTION(BlueprintPure, meta = (BlueprintThreadSafe))
		URPGPlayerAnimInstance* GetPlayerAnimInstance() const;

	/** The family graph supplies its original configured fallback. This never
	 *  loads content on the animation evaluation thread. */
	UFUNCTION(BlueprintPure, meta = (BlueprintThreadSafe))
	UBlendSpace* GetArmedNormalLocomotion(UBlendSpace* Fallback) const;

protected:
	/** Optional per-weapon local content path; empty in unrelated layer families. */
	UPROPERTY(EditDefaultsOnly, Category = "AnimData|LocomotionData")
	FString OptionalArmedNormalLocomotionPath;

private:
	friend class FRPGGreatSwordLocomotionTest;
	void ResolveArmedNormalLocomotion();
	static bool IsValidArmedNormalProfile(const UBlendSpace* Candidate);

	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> ResolvedArmedNormalLocomotion;
	void RefreshPlayerAnimInstance();
	UPROPERTY(Transient)
	TObjectPtr<URPGPlayerAnimInstance> CachedPlayerAnimInstance;
};
