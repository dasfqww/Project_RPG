#include "AnimNotify/RPGAnimNotify_Footstep.h"

#include "Character/RPGPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Riding/RPGRidingAnimFrame.h"
#include "SeepPool.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "WaterBodyActor.h"
#include "WaterBodyManager.h"
#include "WaterSubsystem.h"

namespace
{
bool IsFootInWater(const UWorld& World, const FVector& GroundPoint)
{
	const FWaterBodyManager* Manager = UWaterSubsystem::GetWaterBodyManager(&World);
	if (!Manager || !Manager->HasAnyWaterBodies())
	{
		return false;
	}

	// The terrain can sit a few centimetres below the water collision hull at the lake bottom.
	// Sample just above the sole for the footprint, then compare the actual contact to the waterline.
	const FVector HalfExtent(0.5, 0.5, 3.0);
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RPGFootstepWater), false);
	Params.bIgnoreBlocks = true;
	World.OverlapMultiByChannel(Overlaps, GroundPoint + FVector(0, 0, HalfExtent.Z), FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeBox(HalfExtent), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AWaterBody* Body = Cast<AWaterBody>(Overlap.GetActor());
		const UWaterBodyComponent* Water = Body ? Body->GetWaterBodyComponent() : nullptr;
		if (Water)
		{
			const auto Info = Water->TryQueryWaterInfoClosestToWorldLocation(GroundPoint,
				EWaterBodyQueryFlags::ComputeImmersionDepth | EWaterBodyQueryFlags::IncludeWaves);
			if (Info.HasValue() && !Info.GetValue().IsInExclusionVolume() && Info.GetValue().IsInWater())
			{
				return true;
			}
		}
	}
	return false;
}
}

FString URPGAnimNotify_Footstep::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Footstep (%s)"), *FootBone.ToString());
}

float URPGAnimNotify_Footstep::GetDefaultTriggerWeightThreshold_Implementation() const
{
	return 0.5f;
}

USoundBase* URPGFootstepAudioData::ResolveSound(EPhysicalSurface Surface) const
{
	const FRPGFootstepSurfaceSounds* Set = SurfaceSounds.Find(Surface);
	if (Set && !Set->Variants.IsEmpty())
	{
		const int32 Count = Set->Variants.Num();
		const int32 Start = FMath::RandRange(0, Count - 1);
		for (int32 Offset = 0; Offset < Count; ++Offset)
		{
			USoundBase* Sound = Set->Variants[(Start + Offset) % Count];
			if (IsValid(Sound))
			{
				return Sound;
			}
		}
	}
	return DefaultSound;
}

bool URPGAnimNotify_Footstep::FindContact(const ACharacter& Character, const FVector& Foot, FHitResult& Hit)
{
	UWorld* World = Character.GetWorld();
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	if (!World || !Movement)
	{
		return false;
	}

	// Query at the contacting foot, so crossing the boundary between two surfaces works per step.
	const FVector Start = Foot + FVector(0.f, 0.f, 20.f);
	const FVector End = Foot - FVector(0.f, 0.f, 55.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RPGFootstep), true, &Character);
	Params.bReturnPhysicalMaterial = true;
	Params.bReturnFaceIndex = true;
	const ECollisionChannel FloorChannel = Character.GetCapsuleComponent()->GetCollisionObjectType();
	if (!World->LineTraceSingleByChannel(Hit, Start, End, FloorChannel, Params))
	{
		Params.bTraceComplex = false;
		if (!World->LineTraceSingleByChannel(Hit, Start, End, FloorChannel, Params))
		{
			return false;
		}
	}
	return Movement->IsWalkable(Hit);
}

EPhysicalSurface URPGAnimNotify_Footstep::ResolveContactSurface(const FHitResult& Hit)
{
	const UPrimitiveComponent* Component = Hit.GetComponent();
	if (UWorld* World = Component ? Component->GetWorld() : nullptr)
	{
		if (const UPhysicalMaterial* Cover = ASeepPool::FindGroundCover(*World, Hit.ImpactPoint))
		{
			return UPhysicalMaterial::DetermineSurfaceType(Cover);
		}
		if (IsFootInWater(*World, Hit.ImpactPoint))
		{
			return SurfaceType7;
		}
	}
	if (Hit.PhysMaterial.IsValid())
	{
		return UGameplayStatics::GetSurfaceType(Hit);
	}
	if (!Component)
	{
		return SurfaceType_Default;
	}
	const FBodyInstance* Body = Component->GetBodyInstance(Hit.BoneName);
	if (Body && Body->GetPhysMaterialOverride())
	{
		return UPhysicalMaterial::DetermineSurfaceType(Body->GetPhysMaterialOverride());
	}
	// Some complex Chaos traces supply a face index but no physical-material user data.
	// Use the material of the actual collision face, rather than the mesh's first slot.
	int32 SectionIndex = INDEX_NONE;
	if (Hit.FaceIndex != INDEX_NONE)
	{
		if (const UMaterialInterface* Material = Component->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, SectionIndex))
		{
			return UPhysicalMaterial::DetermineSurfaceType(Material->GetPhysicalMaterial());
		}
	}
	return Body ? UPhysicalMaterial::DetermineSurfaceType(Body->GetSimplePhysicalMaterial()) : SurfaceType_Default;
}

void URPGAnimNotify_Footstep::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!IsValid(MeshComp) || !IsValid(AudioData))
	{
		return;
	}
	UWorld* World = MeshComp->GetWorld();
	const ARPGPlayer* Player = Cast<ARPGPlayer>(MeshComp->GetOwner());
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer
		|| !IsValid(Player) || Player->GetMesh() != MeshComp || !MeshComp->DoesSocketExist(FootBone))
	{
		return;
	}
	const UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
	if (!Movement || !Movement->IsMovingOnGround() || Movement->Velocity.SizeSquared2D() < FMath::Square(10.f)
		|| RPGRidingAnim::Capture(MeshComp).bHasAnchor)
	{
		return;
	}
	FHitResult Hit;
	if (!FindContact(*Player, MeshComp->GetSocketLocation(FootBone), Hit))
	{
		return;
	}
	USoundBase* Sound = AudioData->ResolveSound(ResolveContactSurface(Hit));
	if (IsValid(Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(MeshComp, Sound, Hit.ImpactPoint, FRotator::ZeroRotator,
			1.f, FMath::FRandRange(0.94f, 1.06f), 0.f, AudioData->Attenuation, AudioData->Concurrency, Player);
	}
}
