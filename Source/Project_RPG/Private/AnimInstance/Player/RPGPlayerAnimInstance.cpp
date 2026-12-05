// Fill out your copyright notice in the Description page of Project Settings.

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Character/RPGPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/PackageName.h"
#include "RPGGameplayTags.h"

void URPGPlayerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningPlayerCharacter = Cast<ARPGPlayer>(OwningCharacter);
	ResetRelaxState();
	ResetWeaponState();
	RidingFrame = {};
	ResolveUnarmedLocomotion();
	ResolveUnarmedTransitions();
}

UBlendSpace* URPGPlayerAnimInstance::SelectUnarmedLocomotion(UBlendSpace* Fallback, UBlendSpace* Candidate)
{
	if (!IsValid(Fallback) || !IsValid(Candidate) || !Fallback->GetSkeleton()
		|| Candidate->GetSkeleton() != Fallback->GetSkeleton()
		|| Candidate->GetClass() != Fallback->GetClass())
	{
		return Fallback;
	}
	const auto& Samples = Candidate->GetBlendSamples();
	if (Samples.Num() < 3) return Fallback;
	for (const FBlendSample& Sample : Samples)
	{
		if (!IsValid(Sample.Animation) || Sample.Animation->GetSkeleton() != Candidate->GetSkeleton()
			|| Sample.Animation->HasRootMotion())
		{
			return Fallback;
		}
	}
	return Candidate;
}

void URPGPlayerAnimInstance::ResolveUnarmedLocomotion()
{
	UnarmedLocomotionBlendSpace = DefaultUnarmedLocomotion;
	if (!DefaultUnarmedLocomotion || OptionalUnarmedLocomotionPath.IsEmpty()) return;
	const FSoftObjectPath Path(OptionalUnarmedLocomotionPath);
	if (!Path.IsValid() || !FPackageName::DoesPackageExist(Path.GetLongPackageName())) return;
	UnarmedLocomotionBlendSpace = SelectUnarmedLocomotion(DefaultUnarmedLocomotion,
		Cast<UBlendSpace>(Path.TryLoad()));
}

void URPGPlayerAnimInstance::ResetUnarmedTransitions()
{
	UnarmedTransitionState.Reset();
	bUseUnarmedTransitionPose = false;
}

void URPGPlayerAnimInstance::ResolveUnarmedTransitions()
{
	ResetUnarmedTransitions();
	UnarmedTransitionClips.Reset();
	UnarmedTransitionAnimation = nullptr;
	UnarmedTransitionTime = 0.f;
	if (!DefaultUnarmedLocomotion) return;
	for (const FBlendSample& Sample : DefaultUnarmedLocomotion->GetBlendSamples())
	{
		if (Sample.Animation && FMath::IsNearlyZero(Sample.SampleValue.X))
		{
			UnarmedTransitionAnimation = Sample.Animation; // Well-defined inactive pose even without the pack.
			break;
		}
	}
	if (!UnarmedLocomotionBlendSpace || UnarmedLocomotionBlendSpace == DefaultUnarmedLocomotion) return;
	static const TCHAR* Names[] = { TEXT("A_CommonStart"), TEXT("A_CommonStop"), TEXT("A_CommonTurnLeft"),
		TEXT("A_CommonTurnRight"), TEXT("A_CommonTurnAround") };
	static_assert(UE_ARRAY_COUNT(Names) == FRPGUnarmedTransitionState::Count);
	for (const TCHAR* Name : Names)
	{
		const FSoftObjectPath Path(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/Transitions/%s.%s"), Name, Name));
		if (!FPackageName::DoesPackageExist(Path.GetLongPackageName())) { UnarmedTransitionClips.Reset(); return; }
		auto* Sequence = Cast<UAnimSequence>(Path.TryLoad());
		if (!Sequence || Sequence->GetSkeleton() != DefaultUnarmedLocomotion->GetSkeleton()
			|| Sequence->HasRootMotion() || !FMath::IsFinite(Sequence->GetPlayLength()) || Sequence->GetPlayLength() <= .1f)
		{
			UnarmedTransitionClips.Reset();
			return;
		}
		UnarmedTransitionDurations[UnarmedTransitionClips.Num()] = FMath::Min(Sequence->GetPlayLength(), .65f);
		UnarmedTransitionClips.Add(Sequence);
	}
}

void URPGPlayerAnimInstance::UpdateUnarmedTransitions(float DeltaSeconds)
{
	const bool bEligible = UnarmedTransitionClips.Num() == FRPGUnarmedTransitionState::Count
		&& IsValid(OwningPlayerCharacter) && IsValid(OwningMovementComponent) && LocomotionFrame.bValid
		&& OwningMovementComponent->IsMovingOnGround() && !OwningPlayerCharacter->bIsCrouched
		&& !bUseArmedLocomotion && !RidingFrame.bHasAnchor && !IsAnyMontagePlaying()
		&& !DoesOwnerHaveTag(RPGGameplayTags::Shared_Status_Death)
		&& !DoesOwnerHaveTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock")));
	const auto PreviousPhase = UnarmedTransitionState.Phase;
	UnarmedTransitionState.Update(LocomotionFrame.Velocity, DeltaSeconds, bEligible, UnarmedTransitionDurations);
	const auto Phase = UnarmedTransitionState.Phase;
	bUseUnarmedTransitionPose = Phase != ERPGUnarmedTransition::None;
	if (bUseUnarmedTransitionPose)
	{
		const int32 Index = static_cast<int32>(Phase);
		UnarmedTransitionAnimation = UnarmedTransitionClips[Index];
		UnarmedTransitionTime = FMath::Clamp(UnarmedTransitionState.Elapsed / UnarmedTransitionDurations[Index], 0.f, 1.f)
			* UnarmedTransitionAnimation->GetPlayLength();
	}
	else if (bEligible && PreviousPhase != ERPGUnarmedTransition::None && UnarmedTransitionAnimation)
	{
		// Keep the end pose available during the graph's short blend-out, not a null/reference pose.
		UnarmedTransitionTime = UnarmedTransitionAnimation->GetPlayLength();
	}
}

void URPGPlayerAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	OwningPlayerCharacter = Cast<ARPGPlayer>(OwningCharacter);
	RidingFrame = IsValid(OwningPlayerCharacter) ? RPGRidingAnim::Capture(GetSkelMeshComponent()) : FRPGRidingAnimFrame{};
	ResetWeaponState();
	const auto* Loadout = IsValid(OwningPlayerCharacter)
		? OwningPlayerCharacter->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>() : nullptr;
	if (IsValid(Loadout))
	{
		bHasActiveWeapon = Loadout->HasActiveWeapon();
		WeaponCarryState = Loadout->GetCarryState();
		bUseArmedLocomotion = bHasActiveWeapon && WeaponCarryState != ERPGWeaponCarryState::Stowed;
	}
	UpdateUnarmedTransitions(DeltaSeconds);
}

void URPGPlayerAnimInstance::ResetWeaponState()
{
	bHasActiveWeapon = false;
	WeaponCarryState = ERPGWeaponCarryState::Stowed;
	bUseArmedLocomotion = false;
}

void URPGPlayerAnimInstance::ResetRelaxState()
{
	IdleElapsedTime = 0.f;
	bShouldEnterRelaxState = false;
}

void URPGPlayerAnimInstance::NativeUninitializeAnimation()
{
	ResetUnarmedTransitions();
	UnarmedTransitionClips.Reset();
	UnarmedTransitionAnimation = nullptr;
	UnarmedTransitionTime = 0.f;
	UnarmedLocomotionBlendSpace = nullptr;
	RidingFrame = {};
	OwningPlayerCharacter = nullptr;
	ResetRelaxState();
	ResetWeaponState();
	Super::NativeUninitializeAnimation();
}

void URPGPlayerAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	if (!LocomotionFrame.bValid || bHasAcceleration || RidingFrame.bHasAnchor)
	{
		ResetRelaxState();
	}

	else
	{
		IdleElapsedTime += DeltaSeconds;
		bShouldEnterRelaxState = (IdleElapsedTime >= EnterRelaxStateThreshold);
	}
}
