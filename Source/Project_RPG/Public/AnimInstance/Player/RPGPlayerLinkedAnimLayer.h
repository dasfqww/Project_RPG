// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimInstance/RPGBaseAnimInstance.h"
#include "AnimInstance/Player/RPGUnarmedJumpState.h"
#include "RPGPlayerLinkedAnimLayer.generated.h"

class URPGPlayerAnimInstance;
class UBlendSpace;
class UAnimSequence;
class URPGWeaponActionProfile;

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

	/** Directional pose is optional; the caller retains its normal pose when unavailable. */
	UFUNCTION(BlueprintPure, meta = (BlueprintThreadSafe))
	UBlendSpace* GetArmedDirectionalLocomotion(UBlendSpace* Fallback) const;
	UFUNCTION(BlueprintPure, meta = (BlueprintThreadSafe))
	bool ShouldUseArmedDirectionalLocomotion(UBlendSpace* Fallback) const;
	UFUNCTION(BlueprintPure, meta = (BlueprintThreadSafe))
	float GetArmedLocomotionDirection() const;

protected:
	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|Weapon")
	TObjectPtr<UAnimSequence> WeaponJumpAnimation;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|Weapon")
	float WeaponJumpTime = 0.f;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|Weapon")
	bool bUseWeaponJumpPose = false;
	/** Optional per-weapon local content path; empty in unrelated layer families. */
	UPROPERTY(EditDefaultsOnly, Category = "AnimData|LocomotionData")
	FString OptionalArmedNormalLocomotionPath;
	UPROPERTY(EditDefaultsOnly, Category = "AnimData|LocomotionData")
	FString OptionalArmedDirectionalLocomotionPath;

private:
	friend class FRPGGreatSwordLocomotionTest;
	void ResolveArmedNormalLocomotion();
	void UpdateWeaponJump(float DeltaSeconds);
	void ResetWeaponJump();
	FRPGUnarmedJumpState WeaponJumpState;
	TWeakObjectPtr<URPGWeaponActionProfile> JumpProfile;
	float JumpDurations[FRPGUnarmedJumpState::Count] = {};
	bool bValidJumpClips = false;
	static bool IsValidArmedNormalProfile(const UBlendSpace* Candidate);

	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> ResolvedArmedNormalLocomotion;
	void RefreshPlayerAnimInstance();
	UPROPERTY(Transient)
	TObjectPtr<URPGPlayerAnimInstance> CachedPlayerAnimInstance;
	void ResolveArmedDirectionalLocomotion();
	static bool IsValidArmedDirectionalProfile(const UBlendSpace* Candidate);
	UPROPERTY(Transient)
	TObjectPtr<UBlendSpace> ResolvedArmedDirectionalLocomotion;
	bool bCapturedDirectionalTargetLock = false;
};
