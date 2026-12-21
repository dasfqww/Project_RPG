// Fill out your copyright notice in the Description page of Project Settings.

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AnimNotify/RPGStreamedNiagara.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PlayerClass/RPGPlayerClassLoader.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Character/RPGPlayer.h"
#include "Character/RPGPlayerAppearance.h"
#include "Combat/RPGCombatControlTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/PackageName.h"
#include "RPGGameplayTags.h"

void URPGPlayerAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	// The main graph and its linked weapon layer have finished blending. The
	// component has not yet updated kinematics, socket attachments or followers.
	if (IsValid(OwningPlayerCharacter) && GetSkelMeshComponent() == OwningPlayerCharacter->GetMesh())
	{
		if (auto* Appearance = OwningPlayerCharacter->FindComponentByClass<URPGPlayerAppearance>())
		{
			Appearance->UpdateWeaponGrip(GetDeltaSeconds(), bUseArmedLocomotion && !RidingFrame.bHasAnchor);
		}
	}
}

void URPGPlayerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (GetWorld() && GetWorld()->IsGameWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		OnMontageStarted.AddUniqueDynamic(this, &ThisClass::PrepareMontagePresentation);
		OnMontageEnded.AddUniqueDynamic(this, &ThisClass::ReleaseMontagePresentation);
	}

	OwningPlayerCharacter = Cast<ARPGPlayer>(OwningCharacter);
	ResetRelaxState();
	ResetWeaponState();
	RidingFrame = {};
	ResolveUnarmedLocomotion();
	ResolveUnarmedTransitions();
	ResolveUnarmedJump();
	ResolveUnarmedTurnInPlace();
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

UBlendSpace* URPGPlayerAnimInstance::SelectUnarmedSprintLocomotion(UBlendSpace* Base, UBlendSpace* Candidate)
{
	if (!IsValid(Base) || !Base->IsA<UBlendSpace1D>() || !IsValid(Candidate) || Base == Candidate
		|| SelectUnarmedLocomotion(Base, Candidate) != Candidate) return Base;
	const auto& BaseSamples = Base->GetBlendSamples();
	const auto& ExtendedSamples = Candidate->GetBlendSamples();
	if (BaseSamples.Num() != 3 || ExtendedSamples.Num() != BaseSamples.Num() + 1) return Base;
	const FBlendParameter& BaseAxis = Base->GetBlendParameter(0);
	const FBlendParameter& ExtendedAxis = Candidate->GetBlendParameter(0);
	if (!FMath::IsFinite(ExtendedAxis.Min) || !FMath::IsFinite(ExtendedAxis.Max)
		|| !FMath::IsNearlyEqual(ExtendedAxis.Min, BaseAxis.Min) || ExtendedAxis.Max <= BaseAxis.Max
		|| BaseAxis.bWrapInput || ExtendedAxis.bWrapInput) return Base;

	// The new profile may extend the speed range, but must leave every existing
	// gait sample (including its rate/mirroring/frame settings) exactly intact.
	TSet<int32> Preserved;
	for (const FBlendSample& Original : BaseSamples)
	{
		const int32 Index = ExtendedSamples.IndexOfByPredicate([&](const FBlendSample& Sample)
		{
			return Original.Animation == Sample.Animation && Original.SampleValue.Equals(Sample.SampleValue, .01f)
				&& FMath::IsNearlyEqual(Original.RateScale, Sample.RateScale)
				&& Original.bMirror == Sample.bMirror && Original.bUseSingleFrameForBlending == Sample.bUseSingleFrameForBlending
				&& Original.FrameIndexToSample == Sample.FrameIndexToSample;
		});
		if (Index == INDEX_NONE || Preserved.Contains(Index)) return Base;
		Preserved.Add(Index);
	}
	for (int32 Index = 0; Index < ExtendedSamples.Num(); ++Index)
	{
		if (Preserved.Contains(Index)) continue;
		const FBlendSample& Sprint = ExtendedSamples[Index];
		if (Sprint.SampleValue.ContainsNaN() || !FMath::IsFinite(Sprint.RateScale) || Sprint.RateScale <= 0.f
			|| Sprint.SampleValue.X <= BaseAxis.Max || !FMath::IsNearlyEqual(Sprint.SampleValue.X, ExtendedAxis.Max, .01f)
			|| !FMath::IsNearlyZero(Sprint.SampleValue.Y) || !FMath::IsNearlyZero(Sprint.SampleValue.Z)
			|| Sprint.bUseSingleFrameForBlending || Sprint.bMirror || !Sprint.Animation->bForceRootLock
			|| BaseSamples.ContainsByPredicate([&](const FBlendSample& Original) { return Original.Animation == Sprint.Animation; }))
		{
			return Base;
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
	if (UnarmedLocomotionBlendSpace == DefaultUnarmedLocomotion) return;
	// Like the base pack, this is a one-time local optional lookup, not a BP/cook dependency.
	const FSoftObjectPath SprintPath(TEXT("/Game/LocalRPGAnimations/Common/Sprint/BS_UnarmedPackSprint.BS_UnarmedPackSprint"));
	if (FPackageName::DoesPackageExist(SprintPath.GetLongPackageName()))
	{
		UnarmedLocomotionBlendSpace = SelectUnarmedSprintLocomotion(UnarmedLocomotionBlendSpace,
			Cast<UBlendSpace>(SprintPath.TryLoad()));
	}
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

void URPGPlayerAnimInstance::ResolveUnarmedJump()
{
	UnarmedJumpState.Reset();
	UnarmedJumpClips.Reset();
	if (!DefaultUnarmedLocomotion || !UnarmedLocomotionBlendSpace
		|| UnarmedLocomotionBlendSpace == DefaultUnarmedLocomotion) return;
	using Phase = ERPGUnarmedJumpPhase;
	static const TCHAR* Names[] = { TEXT("A_CommonJumpStart"), TEXT("A_CommonJumpStartMoving"),
		TEXT("A_CommonJumpAir"), TEXT("A_CommonLandIdle"), TEXT("A_CommonLandWalk"), TEXT("A_CommonLandRun") };
	static_assert(UE_ARRAY_COUNT(Names) == FRPGUnarmedJumpState::Count);
	for (const TCHAR* Name : Names)
	{
		const FSoftObjectPath Path(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/Jump/%s.%s"), Name, Name));
		if (!FPackageName::DoesPackageExist(Path.GetLongPackageName())) { UnarmedJumpClips.Reset(); return; }
		auto* Sequence = Cast<UAnimSequence>(Path.TryLoad());
		if (!Sequence || Sequence->GetSkeleton() != DefaultUnarmedLocomotion->GetSkeleton()
			|| Sequence->HasRootMotion() || !Sequence->bForceRootLock || !FMath::IsFinite(Sequence->GetPlayLength())
			|| Sequence->GetPlayLength() <= .1f)
		{
			UnarmedJumpClips.Reset();
			return;
		}
		const int32 Index = UnarmedJumpClips.Num();
		const Phase ClipPhase = static_cast<Phase>(Index);
		const float Length = Sequence->GetPlayLength();
		// Fit takeoff into the rising part of the physical jump. Landing plays at
		// authored cadence then blends back to locomotion rather than accelerating
		// the entire multi-step recovery animation.
		UnarmedJumpDurations[Index] = ClipPhase == Phase::AirLoop ? Length : FMath::Min(Length,
			(ClipPhase == Phase::TakeoffIdle || ClipPhase == Phase::TakeoffMoving) ? .28f :
			(ClipPhase == Phase::LandIdle ? .65f : .45f));
		UnarmedJumpClips.Add(Sequence);
	}
}

bool URPGPlayerAnimInstance::UpdateUnarmedJump(float DeltaSeconds)
{
	const bool bEligible = UnarmedJumpClips.Num() == FRPGUnarmedJumpState::Count
		&& IsValid(OwningPlayerCharacter) && IsValid(OwningMovementComponent) && LocomotionFrame.bValid
		&& !OwningPlayerCharacter->bIsCrouched && !bUseArmedLocomotion && !RidingFrame.bHasAnchor
		&& !IsAnyMontagePlaying() && !RPGCombatControl::IsActionBlocked(OwningPlayerCharacter)
		&& !DoesOwnerHaveTag(RPGGameplayTags::Shared_Status_Death)
		&& !DoesOwnerHaveTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock")));
	const bool bOnGround = bEligible && OwningMovementComponent->IsMovingOnGround();
	const bool bFalling = bEligible && OwningMovementComponent->IsFalling();
	const auto Previous = UnarmedJumpState.Phase;
	UnarmedJumpState.Update(LocomotionFrame.Velocity, DeltaSeconds, bEligible, bOnGround, bFalling, UnarmedJumpDurations);
	using Phase = ERPGUnarmedJumpPhase;
	const Phase Current = UnarmedJumpState.Phase;
	if (UnarmedJumpState.IsActive())
	{
		// Both optional features share the already-authored unarmed evaluator.
		// Reset ground history throughout flight and landing so neither a stop nor
		// a new start can steal the landing pose or replay on its completion.
		ResetUnarmedTransitions();
		const int32 Index = static_cast<int32>(Current);
		UnarmedTransitionAnimation = UnarmedJumpClips[Index];
		UnarmedTransitionTime = UnarmedJumpState.Elapsed;
		if (Current == Phase::TakeoffIdle || Current == Phase::TakeoffMoving)
		{
			UnarmedTransitionTime = FMath::Clamp(UnarmedJumpState.Elapsed / UnarmedJumpDurations[Index], 0.f, 1.f)
				* UnarmedTransitionAnimation->GetPlayLength();
		}
		bUseUnarmedTransitionPose = true;
		return true;
	}
	if (Previous != Phase::None)
	{
		ResetUnarmedTransitions();
		if (bOnGround && UnarmedJumpState.bInitialized && Previous >= Phase::LandIdle && Previous <= Phase::LandRun)
		{
			UnarmedTransitionTime = UnarmedJumpDurations[static_cast<int32>(Previous)];
		}
		return true; // Preserve blend-out and let ground locomotion seed fresh history next update.
	}
	return false;
}

void URPGPlayerAnimInstance::ResolveUnarmedTurnInPlace()
{
	UnarmedTurnInPlaceState.Reset();
	UnarmedTurnInPlaceClips.Reset();
	if (!DefaultUnarmedLocomotion || !UnarmedLocomotionBlendSpace
		|| UnarmedLocomotionBlendSpace == DefaultUnarmedLocomotion) return;
	static const TCHAR* Names[] = {
		TEXT("A_CommonIdleTurnLeft45"), TEXT("A_CommonIdleTurnLeft90"), TEXT("A_CommonIdleTurnLeft135"),
		TEXT("A_CommonIdleTurnRight45"), TEXT("A_CommonIdleTurnRight90"), TEXT("A_CommonIdleTurnRight135"),
		TEXT("A_CommonIdleTurnAround")
	};
	static_assert(UE_ARRAY_COUNT(Names) == FRPGUnarmedTurnInPlaceState::Count);
	for (const TCHAR* Name : Names)
	{
		const FSoftObjectPath Path(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/TurnInPlace/%s.%s"), Name, Name));
		if (!FPackageName::DoesPackageExist(Path.GetLongPackageName())) { UnarmedTurnInPlaceClips.Reset(); return; }
		auto* Sequence = Cast<UAnimSequence>(Path.TryLoad());
		if (!Sequence || Sequence->GetSkeleton() != DefaultUnarmedLocomotion->GetSkeleton()
			|| Sequence->HasRootMotion() || !Sequence->bForceRootLock || !FMath::IsFinite(Sequence->GetPlayLength())
			|| Sequence->GetPlayLength() <= .1f)
		{
			UnarmedTurnInPlaceClips.Reset();
			return;
		}
		UnarmedTurnInPlaceDurations[UnarmedTurnInPlaceClips.Num()] = FMath::Min(Sequence->GetPlayLength(), 1.f);
		UnarmedTurnInPlaceClips.Add(Sequence);
	}
}

void URPGPlayerAnimInstance::UpdateUnarmedTurnInPlace(float DeltaSeconds)
{
	// Jump/landing and moving transitions keep priority in the shared evaluator.
	// In contrast to moving turns, stationary unarmed target-lock facing IS
	// eligible: it changes actual pawn yaw, whereas free camera orbit does not.
	const bool bEligible = !bUseUnarmedTransitionPose
		&& UnarmedTurnInPlaceClips.Num() == FRPGUnarmedTurnInPlaceState::Count
		&& IsValid(OwningPlayerCharacter) && IsValid(OwningMovementComponent) && LocomotionFrame.bValid
		&& OwningMovementComponent->IsMovingOnGround() && !OwningPlayerCharacter->bIsCrouched
		&& LocomotionFrame.Velocity.Size2D() < FRPGUnarmedTurnInPlaceState::MaxIdleSpeed
		&& LocomotionFrame.Acceleration.SizeSquared2D() <= KINDA_SMALL_NUMBER
		&& !bUseArmedLocomotion && !RidingFrame.bHasAnchor && !IsAnyMontagePlaying()
		&& !RPGCombatControl::IsActionBlocked(OwningPlayerCharacter)
		&& !DoesOwnerHaveTag(RPGGameplayTags::Shared_Status_Death);
	const auto Previous = UnarmedTurnInPlaceState.Phase;
	UnarmedTurnInPlaceState.Update(LocomotionFrame.Rotation.Yaw,
		bEligible ? OwningPlayerCharacter->GetActorLocation() : FVector::ZeroVector,
		DeltaSeconds, bEligible, UnarmedTurnInPlaceDurations);
	if (UnarmedTurnInPlaceState.IsActive())
	{
		const int32 Index = static_cast<int32>(UnarmedTurnInPlaceState.Phase);
		UnarmedTransitionAnimation = UnarmedTurnInPlaceClips[Index];
		UnarmedTransitionTime = FMath::Clamp(UnarmedTurnInPlaceState.Elapsed / UnarmedTurnInPlaceDurations[Index], 0.f, 1.f)
			* UnarmedTransitionAnimation->GetPlayLength();
		bUseUnarmedTransitionPose = true;
	}
	else if (bEligible && Previous != ERPGUnarmedTurnInPlace::None && UnarmedTurnInPlaceState.bInitialized
		&& UnarmedTurnInPlaceState.Elapsed >= UnarmedTurnInPlaceDurations[static_cast<int32>(Previous)])
	{
		// Hold the final sampled pose for the existing blend-out.
		UnarmedTransitionTime = UnarmedTurnInPlaceClips[static_cast<int32>(Previous)]->GetPlayLength();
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
	if (UpdateUnarmedJump(DeltaSeconds))
	{
		UnarmedTurnInPlaceState.Reset();
	}
	else
	{
		UpdateUnarmedTransitions(DeltaSeconds);
		UpdateUnarmedTurnInPlace(DeltaSeconds);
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

void URPGPlayerAnimInstance::PrepareMontagePresentation(UAnimMontage* Montage)
{
	// Replicated playback, equipment and skills share this path. The observer
	// never needs the owner's class, grants or refinement configuration.
	auto* World = GetWorld();
	if (!Montage || !World || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return;
	auto* Loader = UGameInstance::GetSubsystem<URPGPlayerClassLoader>(World->GetGameInstance());
	if (!Loader) return;

	TSet<FSoftObjectPath> Paths;
	GatherRPGMontagePresentation(Montage, Paths);
	TArray<TSharedPtr<FRPGSkillAssetLease>> Leases;
	for (const auto& Path : Paths)
		if (auto Lease = Loader->AcquireSkillAsset(Path)) Leases.Add(MoveTemp(Lease));
	if (!Leases.IsEmpty()) MontageLeases.Add(Montage, MoveTemp(Leases));
}

void URPGPlayerAnimInstance::ReleaseMontagePresentation(UAnimMontage* Montage, bool bInterrupted)
{
	// The previous instance can finish blending out after a restart.
	if (Montage && !Montage_IsActive(Montage)) MontageLeases.Remove(Montage);
}

void URPGPlayerAnimInstance::NativeUninitializeAnimation()
{
	OnMontageStarted.RemoveDynamic(this, &ThisClass::PrepareMontagePresentation);
	OnMontageEnded.RemoveDynamic(this, &ThisClass::ReleaseMontagePresentation);
	MontageLeases.Reset();
	ResetUnarmedTransitions();
	UnarmedJumpState.Reset();
	UnarmedJumpClips.Reset();
	UnarmedTurnInPlaceState.Reset();
	UnarmedTurnInPlaceClips.Reset();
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
