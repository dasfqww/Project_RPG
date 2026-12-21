// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimInstance/RPGCharacterAnimInstance.h"
#include "AnimInstance/Player/RPGUnarmedTransitionState.h"
#include "AnimInstance/Player/RPGUnarmedJumpState.h"
#include "AnimInstance/Player/RPGUnarmedTurnInPlaceState.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Riding/RPGRidingAnimFrame.h"
#include "RPGPlayerAnimInstance.generated.h"

class ARPGPlayer;
class UBlendSpace;
class UAnimSequence;
struct FRPGSkillAssetLease;

/**
 * 
 */
UCLASS()
class PROJECT_RPG_API URPGPlayerAnimInstance : public URPGCharacterAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativePostEvaluateAnimation() override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

protected:
	/** Required fallback assigned by the shared AnimBP; clean checkouts need only this asset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		TObjectPtr<UBlendSpace> DefaultUnarmedLocomotion;

	/** Optional local licensed content, deliberately not a hard/soft cook dependency. */
	UPROPERTY(EditDefaultsOnly, Category = "AnimData|LocomotionData")
		FString OptionalUnarmedLocomotionPath = TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack.BS_UnarmedPack");

	/** Resolved on the game thread during initialization; read by the common locomotion graph. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		TObjectPtr<UBlendSpace> UnarmedLocomotionBlendSpace;

	/** Optional cosmetic ground/jump pose snapshot, independent of combat montages. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		TObjectPtr<UAnimSequence> UnarmedTransitionAnimation;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		float UnarmedTransitionTime = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		bool bUseUnarmedTransitionPose = false;

	/** Read by the authored Riding graph; captured without changing weapon AnimLayers or mesh attachment. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Transient, Category = "AnimData|Riding")
		FRPGRidingAnimFrame RidingFrame;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "AnimData|References")
		TObjectPtr<ARPGPlayer> OwningPlayerCharacter;

	// Captured together on the game thread; graph evaluation never queries combat state.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "AnimData|Weapon")
		bool bHasActiveWeapon = false;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "AnimData|Weapon")
		ERPGWeaponCarryState WeaponCarryState = ERPGWeaponCarryState::Stowed;

	/** Keep the armed pose until the sheathing notify actually stows the weapon. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "AnimData|Weapon")
		bool bUseArmedLocomotion = false;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		bool bShouldEnterRelaxState = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AnimData|LocomotionData")
		float EnterRelaxStateThreshold = 5.f;
	
	float IdleElapsedTime = 0.f;

private:
	UFUNCTION()
	void PrepareMontagePresentation(UAnimMontage* Montage);
	UFUNCTION()
	void ReleaseMontagePresentation(UAnimMontage* Montage, bool bInterrupted);

	TMap<TWeakObjectPtr<UAnimMontage>, TArray<TSharedPtr<FRPGSkillAssetLease>>> MontageLeases;

	friend class FRPGAnimInstanceStateTest;
	friend class FRPGAnimWeaponPresentationTest;
	friend class FRPGUnarmedSprintTest;
	void ResetRelaxState();
	void ResetWeaponState();
	void ResolveUnarmedLocomotion();
	static UBlendSpace* SelectUnarmedLocomotion(UBlendSpace* Fallback, UBlendSpace* Candidate);
	static UBlendSpace* SelectUnarmedSprintLocomotion(UBlendSpace* Base, UBlendSpace* Candidate);
	void ResolveUnarmedTransitions();
	void UpdateUnarmedTransitions(float DeltaSeconds);
	void ResetUnarmedTransitions();
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> UnarmedTransitionClips;
	FRPGUnarmedTransitionState UnarmedTransitionState;
	float UnarmedTransitionDurations[FRPGUnarmedTransitionState::Count] = {};
	void ResolveUnarmedJump();
	bool UpdateUnarmedJump(float DeltaSeconds);
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> UnarmedJumpClips;
	FRPGUnarmedJumpState UnarmedJumpState;
	float UnarmedJumpDurations[FRPGUnarmedJumpState::Count] = {};
	void ResolveUnarmedTurnInPlace();
	void UpdateUnarmedTurnInPlace(float DeltaSeconds);
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> UnarmedTurnInPlaceClips;
	FRPGUnarmedTurnInPlaceState UnarmedTurnInPlaceState;
	float UnarmedTurnInPlaceDurations[FRPGUnarmedTurnInPlaceState::Count] = {};
};
