// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Misc/PackageName.h"

void URPGPlayerLinkedAnimLayer::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ResolveArmedNormalLocomotion();
	RefreshPlayerAnimInstance();
}

void URPGPlayerLinkedAnimLayer::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	RefreshPlayerAnimInstance();
}

void URPGPlayerLinkedAnimLayer::NativeUninitializeAnimation()
{
	CachedPlayerAnimInstance = nullptr;
	ResolvedArmedNormalLocomotion = nullptr;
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