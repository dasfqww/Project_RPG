// Fill out your copyright notice in the Description page of Project Settings.

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Character/RPGPlayer.h"
#include "Misc/PackageName.h"

void URPGPlayerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningPlayerCharacter = Cast<ARPGPlayer>(OwningCharacter);
	ResetRelaxState();
	ResetWeaponState();
	RidingFrame = {};
	ResolveUnarmedLocomotion();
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
