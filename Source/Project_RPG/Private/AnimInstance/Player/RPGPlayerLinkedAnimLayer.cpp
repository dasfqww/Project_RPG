// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Misc/PackageName.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/SkeletalMesh.h"
#include "RPGGameplayTags.h"

void URPGPlayerLinkedAnimLayer::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ResetWeaponJump();
	ResolveArmedNormalLocomotion();
	ResolveArmedDirectionalLocomotion();
	bCapturedDirectionalTargetLock = false;
	RefreshPlayerAnimInstance();
}

void URPGPlayerLinkedAnimLayer::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	RefreshPlayerAnimInstance();
	UpdateWeaponJump(DeltaSeconds);
	// Read the base layer's game-thread tag snapshot, never a live ASC from graph evaluation.
	bCapturedDirectionalTargetLock = ResolvedArmedDirectionalLocomotion && CachedPlayerAnimInstance
		&& DoesOwnerHaveTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock")));
}

void URPGPlayerLinkedAnimLayer::NativeUninitializeAnimation()
{
	CachedPlayerAnimInstance = nullptr;
	ResolvedArmedNormalLocomotion = nullptr;
	ResolvedArmedDirectionalLocomotion = nullptr;
	bCapturedDirectionalTargetLock = false;
	ResetWeaponJump();
	Super::NativeUninitializeAnimation();
}

void URPGPlayerLinkedAnimLayer::RefreshPlayerAnimInstance()
{
	const USkeletalMeshComponent* Mesh = GetOwningComponent();
	CachedPlayerAnimInstance = Mesh ? Cast<URPGPlayerAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
}

URPGPlayerAnimInstance* URPGPlayerLinkedAnimLayer::GetPlayerAnimInstance() const
{
	return CachedPlayerAnimInstance;
}

bool URPGPlayerLinkedAnimLayer::IsValidArmedNormalProfile(const UBlendSpace* Candidate)
{
	if (!IsValid(Candidate) || !Candidate->IsA<UBlendSpace1D>() || !Candidate->GetSkeleton()) return false;
	const auto& Samples = Candidate->GetBlendSamples();
	const auto& Axis = Candidate->GetBlendParameter(0);
	if (Samples.Num() != 4 || Axis.bWrapInput || !FMath::IsFinite(Axis.Min) || !FMath::IsFinite(Axis.Max)
		|| !FMath::IsNearlyZero(Axis.Min) || !FMath::IsNearlyEqual(Axis.Max, 560.f, .01f)) return false;
	TSet<const UAnimSequence*> Seen;
	TArray<double> Speeds;
	for (const FBlendSample& Sample : Samples)
	{
		if (!IsValid(Sample.Animation) || Sample.Animation->GetSkeleton() != Candidate->GetSkeleton()
			|| Sample.Animation->HasRootMotion() || !Sample.Animation->bForceRootLock
			|| !FMath::IsFinite(Sample.Animation->GetPlayLength()) || Sample.Animation->GetPlayLength() <= .1f
			|| Sample.SampleValue.ContainsNaN() || Sample.SampleValue.X < Axis.Min || Sample.SampleValue.X > Axis.Max
			|| !FMath::IsNearlyZero(Sample.SampleValue.Y) || !FMath::IsNearlyZero(Sample.SampleValue.Z)
			|| !FMath::IsFinite(Sample.RateScale) || Sample.RateScale <= 0.f
			|| Sample.bMirror || Sample.bUseSingleFrameForBlending || Seen.Contains(Sample.Animation))
		{
			return false;
		}
		Speeds.Add(Sample.SampleValue.X);
		Seen.Add(Sample.Animation);
	}
	Speeds.Sort();
	return FMath::IsNearlyZero(Speeds[0], .01)
		&& Speeds[1] > 0.0 && Speeds[1] < 400.0
		&& FMath::IsNearlyEqual(Speeds[2], 400.0, .01)
		&& FMath::IsNearlyEqual(Speeds[3], 560.0, .01);
}

void URPGPlayerLinkedAnimLayer::ResolveArmedNormalLocomotion()
{
	ResolvedArmedNormalLocomotion = nullptr;
	if (OptionalArmedNormalLocomotionPath.IsEmpty()) return;
	const FSoftObjectPath Path(OptionalArmedNormalLocomotionPath);
	if (!Path.IsValid() || !FPackageName::DoesPackageExist(Path.GetLongPackageName())) return;
	UBlendSpace* Candidate = Cast<UBlendSpace>(Path.TryLoad());
	if (IsValidArmedNormalProfile(Candidate))
	{
		ResolvedArmedNormalLocomotion = Candidate;
	}
}

UBlendSpace* URPGPlayerLinkedAnimLayer::GetArmedNormalLocomotion(UBlendSpace* Fallback) const
{
	// Both objects are stable, cached assets. Other weapon families (no path)
	// and incompatible/missing local profiles retain the authored graph input.
	UBlendSpace* Candidate = ResolvedArmedNormalLocomotion.Get();
	return Fallback && Candidate && Fallback->GetClass() == Candidate->GetClass()
		&& Fallback->GetSkeleton() && Candidate->GetSkeleton() == Fallback->GetSkeleton()
		? Candidate : Fallback;
}

bool URPGPlayerLinkedAnimLayer::IsValidArmedDirectionalProfile(const UBlendSpace* Candidate)
{
	// Only regular 2D gait blendspaces: speed along X, actor-relative direction along Y.
	if (!IsValid(Candidate) || Candidate->GetClass() != UBlendSpace::StaticClass() || !Candidate->GetSkeleton()) return false;
	const auto& Speed = Candidate->GetBlendParameter(0);
	const auto& Direction = Candidate->GetBlendParameter(1);
	if (Speed.bWrapInput || !Direction.bWrapInput || !FMath::IsNearlyZero(Speed.Min)
		|| !FMath::IsNearlyEqual(Speed.Max, 560.f, .01f) || !FMath::IsNearlyEqual(Direction.Min, -180.f, .01f)
		|| !FMath::IsNearlyEqual(Direction.Max, 180.f, .01f)) return false;
	const auto& Samples = Candidate->GetBlendSamples();
	constexpr double Speeds[] = { 0., 160., 400., 560. };
	constexpr int32 Directions = 9;
	if (Samples.Num() != UE_ARRAY_COUNT(Speeds) * Directions) return false;
	const FBlendSample* Grid[UE_ARRAY_COUNT(Speeds)][Directions] = {};
	for (const auto& Sample : Samples)
	{
		if (!IsValid(Sample.Animation) || Sample.Animation->GetSkeleton() != Candidate->GetSkeleton()
			|| Sample.Animation->HasRootMotion() || !Sample.Animation->bForceRootLock
			|| !FMath::IsFinite(Sample.Animation->GetPlayLength()) || Sample.Animation->GetPlayLength() <= .1f
			|| Sample.SampleValue.ContainsNaN() || !FMath::IsNearlyZero(Sample.SampleValue.Z)
			|| !FMath::IsFinite(Sample.RateScale) || Sample.RateScale <= 0.f || Sample.bMirror || Sample.bUseSingleFrameForBlending
			|| Sample.SampleValue.Y < -180. || Sample.SampleValue.Y > 180.) return false;
		int32 Row = INDEX_NONE;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Speeds); ++I)
			if (FMath::IsNearlyEqual(Sample.SampleValue.X, Speeds[I], .01)) Row = I;
		const int32 Column = FMath::RoundToInt((Sample.SampleValue.Y + 180.) / 45.);
		if (Row == INDEX_NONE || Column < 0 || Column >= Directions
			|| !FMath::IsNearlyEqual(Sample.SampleValue.Y, -180. + Column * 45., .01) || Grid[Row][Column]) return false;
		Grid[Row][Column] = &Sample;
	}
	for (int32 Row = 0; Row < UE_ARRAY_COUNT(Speeds); ++Row)
	{
		TSet<const UAnimSequence*> Seen;
		for (int32 Column = 0; Column < Directions; ++Column)
		{
			const auto* Sample = Grid[Row][Column];
			if (!Sample) return false;
			if (Row == 0 && (Sample->Animation != Grid[0][0]->Animation || !FMath::IsNearlyEqual(Sample->RateScale, 1.f))) return false;
			Seen.Add(Sample->Animation);
		}
		// The wrapped seam has identical animation and cadence; eight unique moving directions.
		if (Grid[Row][0]->Animation != Grid[Row][Directions-1]->Animation
			|| !FMath::IsNearlyEqual(Grid[Row][0]->RateScale, Grid[Row][Directions-1]->RateScale)
			|| Seen.Num() != (Row == 0 ? 1 : 8)) return false;
	}
	return true;
}

void URPGPlayerLinkedAnimLayer::ResolveArmedDirectionalLocomotion()
{
	ResolvedArmedDirectionalLocomotion = nullptr;
	if (OptionalArmedDirectionalLocomotionPath.IsEmpty()) return;
	const FSoftObjectPath Path(OptionalArmedDirectionalLocomotionPath);
	if (!Path.IsValid() || !FPackageName::DoesPackageExist(Path.GetLongPackageName())) return;
	UBlendSpace* Candidate = Cast<UBlendSpace>(Path.TryLoad());
	if (IsValidArmedDirectionalProfile(Candidate)) ResolvedArmedDirectionalLocomotion = Candidate;
}

UBlendSpace* URPGPlayerLinkedAnimLayer::GetArmedDirectionalLocomotion(UBlendSpace* Fallback) const
{
	UBlendSpace* Candidate = ResolvedArmedDirectionalLocomotion.Get();
	return Fallback && Candidate && Fallback->GetSkeleton() && Candidate->GetSkeleton() == Fallback->GetSkeleton()
		? Candidate : Fallback;
}

bool URPGPlayerLinkedAnimLayer::ShouldUseArmedDirectionalLocomotion(UBlendSpace* Fallback) const
{
	return bCapturedDirectionalTargetLock && ResolvedArmedDirectionalLocomotion
		&& GetArmedDirectionalLocomotion(Fallback) == ResolvedArmedDirectionalLocomotion.Get();
}

float URPGPlayerLinkedAnimLayer::GetArmedLocomotionDirection() const
{
	const float Direction = CachedPlayerAnimInstance ? CachedPlayerAnimInstance->GetCapturedLocomotionDirection() : 0.f;
	return FMath::IsFinite(Direction) ? FMath::Clamp(Direction, -180.f, 180.f) : 0.f;
}

void URPGPlayerLinkedAnimLayer::ResetWeaponJump()
{
	WeaponJumpState.Reset();
	JumpProfile.Reset();
	bValidJumpClips = false;
	bUseWeaponJumpPose = false;
	WeaponJumpAnimation = nullptr;
	WeaponJumpTime = 0.f;
}

void URPGPlayerLinkedAnimLayer::UpdateWeaponJump(float DeltaSeconds)
{
	auto* Character = Cast<ACharacter>(TryGetPawnOwner());
	auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	auto* Loadout = Character ? Character->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>() : nullptr;
	auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
	auto* Profile = Weapon ? Weapon->GetActionProfile() : nullptr;
	if (!Profile)
	{
		if (WeaponJumpAnimation || JumpProfile.IsValid()) ResetWeaponJump();
		return;
	}
	using Phase = ERPGUnarmedJumpPhase;
	if (JumpProfile.Get() != Profile)
	{
		ResetWeaponJump();
		JumpProfile = Profile;
		const auto* Mesh = GetOwningComponent() ? GetOwningComponent()->GetSkeletalMeshAsset() : nullptr;
		bValidJumpClips = Mesh && Profile->JumpClips.Num() == FRPGUnarmedJumpState::Count;
		for (int32 Index = 0; bValidJumpClips && Index < FRPGUnarmedJumpState::Count; ++Index)
		{
			const auto* Clip = Profile->JumpClips[Index].Get();
			bValidJumpClips = Clip && Clip->GetSkeleton() == Mesh->GetSkeleton() && !Clip->HasRootMotion()
				&& Clip->bForceRootLock && FMath::IsFinite(Clip->GetPlayLength()) && Clip->GetPlayLength() > .1f;
			if (bValidJumpClips)
			{
				const Phase State = static_cast<Phase>(Index);
				const float Window = State < Phase::AirLoop ? .28f : .45f;
				JumpDurations[Index] = State == Phase::AirLoop ? Clip->GetPlayLength() : FMath::Min(Window, Clip->GetPlayLength());
			}
		}
	}
	const bool bEligible = bValidJumpClips && Movement && !Character->bIsCrouched
		&& Loadout->GetCarryState() == ERPGWeaponCarryState::Drawn && CachedPlayerAnimInstance
		&& !CachedPlayerAnimInstance->IsAnyMontagePlaying() && !RPGCombatControl::IsActionBlocked(Character)
		&& !DoesOwnerHaveTag(RPGGameplayTags::Shared_Status_Death);
	WeaponJumpState.Update(Movement ? Movement->Velocity : FVector::ZeroVector, DeltaSeconds, bEligible,
		Movement && Movement->IsMovingOnGround(), Movement && Movement->IsFalling(), JumpDurations);
	bUseWeaponJumpPose = WeaponJumpState.IsActive();
	if (bUseWeaponJumpPose)
	{
		const int32 Index = static_cast<int32>(WeaponJumpState.Phase);
		WeaponJumpAnimation = Profile->JumpClips[Index];
		WeaponJumpTime = WeaponJumpState.Elapsed;
		if (WeaponJumpState.Phase < Phase::AirLoop)
			WeaponJumpTime *= WeaponJumpAnimation->GetPlayLength() / JumpDurations[Index];
	}
}
