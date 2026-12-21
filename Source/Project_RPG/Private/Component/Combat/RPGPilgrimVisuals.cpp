#include "Component/Combat/RPGCombatReactionComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "TimerManager.h"

namespace
{
	using EVisual = ERPGPilgrimVisual;
	// GameState smooths its clock after a hitch. Limit local asset wait independently.
	constexpr double MaxServerAge = 2.;
	constexpr double MaxAssetWait = .5;
	constexpr float BellRadius = 450.f;

	bool MatchesCast(EVisual Visual, const TArray<FVector_NetQuantize>& Points)
	{
		switch (Visual)
		{
		case EVisual::Healing:
		case EVisual::Companionship: return Points.IsEmpty();
		case EVisual::Mercy: return Points.Num() == 2;
		case EVisual::GuardianBell:
		case EVisual::Judgment: return Points.Num() >= 2 && Points.Num() <= 5;
		default: return false;
		}
	}

	// The material's three patterns share a clock, with no actor tick or collision.
	struct FPilgrimLight
	{
		ACharacter& Owner;
		UMaterialInterface& Material;
		float Born;

		UMaterialInstanceDynamic* Surface(UPrimitiveComponent* Part, float Pattern, float Variant, float Duration) const
		{
			Part->SetMobility(EComponentMobility::Movable);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCanEverAffectNavigation(false);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCastShadow(false);
			Part->bReceivesDecals = false;
			auto* Light = UMaterialInstanceDynamic::Create(&Material, Part);
			Light->SetScalarParameterValue(TEXT("Born"), Born);
			Light->SetScalarParameterValue(TEXT("Duration"), Duration);
			Light->SetScalarParameterValue(TEXT("Pattern"), Pattern);
			Light->SetScalarParameterValue(TEXT("Variant"), Variant);
			FTimerHandle Expiry;
			Owner.GetWorldTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(Part,
				[Part]() { Part->DestroyComponent(); }), Duration + .05f, false);
			return Light;
		}

		void Mark(const FVector& Location, float Size, bool bHeal, bool bEcho = false) const
		{
			auto* Star = NewObject<UMaterialBillboardComponent>(&Owner, NAME_None, RF_Transient);
			auto* Light = Surface(Star, 0.f, bHeal ? (bEcho ? 2.f : 1.f) : 0.f, bHeal ? .95f : .38f);
			if (bHeal)
			{
				Star->SetupAttachment(Owner.GetRootComponent());
				Star->SetRelativeLocation(Location);
			}
			else Star->SetWorldLocation(Location);
			Star->AddElement(Light, nullptr, false, Size, Size, nullptr);
			Star->RegisterComponent();
		}

		void Plane(UStaticMesh& Mesh, const FTransform& Transform, bool bBell, bool bJudgment = false) const
		{
			auto* Strip = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
			auto* Light = Surface(Strip, bBell ? 2.f : 1.f, bJudgment ? 1.f : 0.f, bBell ? .65f : .34f);
			Strip->SetStaticMesh(&Mesh);
			Strip->SetMaterial(0, Light);
			Strip->SetWorldTransform(Transform);
			Strip->RegisterComponent();
		}

		void Strike(UStaticMesh& Mesh, EVisual Visual, const TArray<FVector_NetQuantize>& Points) const
		{
			const FVector Origin = Points[0];
			FVector Ray = FVector::ZeroVector;
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				Mark(Points[Index], 47.f, false);
				const FVector Delta = Points[Index] - Origin;
				if (Delta.SizeSquared() > Ray.SizeSquared()) Ray = Delta;
			}
			if (Visual == EVisual::GuardianBell)
			{
				// Moving platforms and some arenas have no WorldStatic floor under the caster.
				FVector Ground = Origin - FVector(0, 0, Owner.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				FVector Normal = FVector::UpVector;
				FHitResult Floor;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(PilgrimBellFloor), false, &Owner);
				if (Owner.GetWorld()->LineTraceSingleByObjectType(Floor, Origin, Origin - FVector(0, 0, 200),
					FCollisionObjectQueryParams(ECC_WorldStatic), Params) && Floor.ImpactNormal.Z > .65f)
				{
					Ground = Floor.ImpactPoint;
					Normal = Floor.ImpactNormal;
				}
				const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
				// The outer stroke is at UV radius .45 on a 100 cm plane.
				Plane(Mesh, FTransform(Tilt, Ground + Normal * 4.,
					FVector(BellRadius / 45.f, BellRadius / 45.f, 1.f)), true);
				return;
			}

			// Terminate at the furthest approved contact, even when the shot can pierce.
			const double Length = Ray.Size();
			if (Length < 1.) return;
			const bool bJudgment = Visual == EVisual::Judgment;
			const double Start = FMath::Min(40., Length * .5);
			const FVector Center = Origin + Ray * (.5 + .5 * Start / Length);
			const FVector Scale((Length - Start) / 100., bJudgment ? .82 : .42, 1.);
			const FQuat Along = Ray.Rotation().Quaternion();
			Plane(Mesh, FTransform(Along, Center, Scale), false, bJudgment);
			Plane(Mesh, FTransform(Along * FQuat(FVector::ForwardVector, UE_HALF_PI), Center, Scale), false, bJudgment);
		}
	};
}

void URPGCombatReactionComponent::PresentPilgrimVisual(ERPGPilgrimVisual Visual, const TArray<FVector_NetQuantize>& Points)
{
	double Now;
	if (GetOwner() && GetOwner()->HasAuthority() && MatchesCast(Visual, Points) && ReadServerTime(Now))
		MulticastPilgrimVisual(Visual, Points, Now, GetRecoveryRevision());
}

void URPGCombatReactionComponent::MulticastPilgrimVisual_Implementation(ERPGPilgrimVisual Visual,
	const TArray<FVector_NetQuantize>& Points, double ServerTime, uint32 RecoveryRevision)
{
	if (!FApp::CanEverRender() || GetNetMode() == NM_DedicatedServer || !MatchesCast(Visual, Points)) return;
	const TSoftObjectPtr<UMaterialInterface> Light(FSoftObjectPath(TEXT("/Game/Effects/SkillSignals/M_PilgrimLight.M_PilgrimLight")));
	const TSoftObjectPtr<UStaticMesh> Plane(FSoftObjectPath(TEXT("/Engine/BasicShapes/Plane.Plane")));
	const double ReceivedAt = FPlatformTime::Seconds();
	const auto Show = [this, Visual, Points, ServerTime, RecoveryRevision, Light, Plane, ReceivedAt]()
	{
		double Now;
		auto* Character = Cast<ACharacter>(GetOwner());
		if (!IsValid(Character) || Character->IsActorBeingDestroyed() || !IsRegistered() || !Light.IsValid()
			|| !ReadServerTime(Now) || Now - ServerTime > MaxServerAge || FPlatformTime::Seconds() - ReceivedAt > MaxAssetWait
			|| RecoveryRevision != GetRecoveryRevision()) return;
		const FPilgrimLight FX{ *Character, *Light.Get(), GetWorld()->GetTimeSeconds() };
		if (Points.IsEmpty())
		{
			const bool bEcho = Visual == EVisual::Companionship;
			const float Height = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			FX.Mark(FVector(0, 0, Height + 18.f), bEcho ? 37.f : 52.f, true, bEcho);
		}
		else if (Plane.IsValid()) FX.Strike(*Plane.Get(), Visual, Points);
	};
	if (Light.IsValid() && (Points.IsEmpty() || Plane.IsValid())) Show();
	else
	{
		TArray<FSoftObjectPath> Assets{ Light.ToSoftObjectPath() };
		if (!Points.IsEmpty()) Assets.Add(Plane.ToSoftObjectPath());
		UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets, FStreamableDelegate::CreateWeakLambda(this, Show));
	}
}
