#include "Component/Combat/RPGPilgrimVisuals.h"

#include "Camera/PlayerCameraManager.h"
#include "Component/Combat/RPGCombatReactionComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "TimerManager.h"

namespace
{
	using EVisual = ERPGPilgrimVisual;
	constexpr TCHAR LightPath[] = TEXT("/Game/Effects/SkillSignals/M_PilgrimLight.M_PilgrimLight");
	constexpr TCHAR PlanePath[] = TEXT("/Engine/BasicShapes/Plane.Plane");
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

	// Presentation only. A remote client may receive the hit before the staff is drawn.
	UStaticMeshComponent* DrawnStaff(const AActor& Owner)
	{
		const auto* Loadout = Owner.FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
		const auto* Staff = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
		if (!IsValid(Staff) || Staff->GetWeaponType() != ERPGGladiatorWeaponType::Staff
			|| Loadout->GetCarryState() != ERPGWeaponCarryState::Drawn) return nullptr;
		auto* Mesh = Staff->GetWeaponMesh();
		return IsValid(Mesh) && Mesh->IsRegistered() && Mesh->GetStaticMesh()
			&& Mesh->GetStaticMesh()->GetFName() == TEXT("SM_TrainingStaff") ? Mesh : nullptr;
	}

	bool ReadGem(const USceneComponent& Staff, const FVector& Origin, const FVector& End, FVector& Out)
	{
		// The sunstone in ConfigureElementalistEquipment is centred at local Z = 61 - 19 cm.
		const FVector Gem = Staff.GetComponentTransform().TransformPosition(FVector(0, 0, 42));
		// Ignore stale poses after movement and never shoot backwards at point blank.
		if (FVector::DistSquared(Gem, Origin) > FMath::Square(180.)
			|| FVector::DotProduct(End - Gem, End - Origin) <= 0. || FVector::DistSquared(Gem, End) < 1.) return false;
		Out = Gem;
		return true;
	}

	// M_PilgrimLight uses a shared clock for the marks, beam and ground pattern.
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

		void Mark(EVisual Visual, const FVector& Location) const
		{
			const bool bHeal = Visual == EVisual::Healing || Visual == EVisual::Companionship;
			// Pattern 0 variants in M_PilgrimLight. Bell and Judgment share the gold impact.
			float Variant = 0.f, Size = 72.f;
			switch (Visual)
			{
			case EVisual::Healing:       Variant = 1.f; Size = 52.f; break;
			case EVisual::Companionship: Variant = 2.f; Size = 40.f; break;
			case EVisual::Mercy:         Variant = 3.f; Size = 56.f; break;
			default: break;
			}
			auto* Star = NewObject<UMaterialBillboardComponent>(&Owner, NAME_None, RF_Transient);
			auto* Light = Surface(Star, 0.f, Variant, bHeal ? 1.f : .48f);
			if (bHeal)
			{
				Star->SetupAttachment(Owner.GetRootComponent());
				Star->SetRelativeLocation(Location);
			}
			else Star->SetWorldLocation(Location);
			Star->AddElement(Light, nullptr, false, Size, Size, nullptr);
			Star->RegisterComponent();
		}

		UStaticMeshComponent* Plane(UStaticMesh& Mesh, const FTransform& Transform, EVisual Visual) const
		{
			const bool bBell = Visual == EVisual::GuardianBell;
			const bool bJudgment = Visual == EVisual::Judgment;
			auto* Strip = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
			auto* Light = Surface(Strip, bBell ? 2.f : 1.f, bJudgment ? 1.f : 0.f, bBell ? .82f : .36f);
			Strip->SetStaticMesh(&Mesh);
			Strip->SetMaterial(0, Light);
			Strip->SetWorldTransform(Transform);
			Strip->RegisterComponent();
			return Strip;
		}

		void Strike(UStaticMesh& Mesh, EVisual Visual, const TArray<FVector_NetQuantize>& Points) const
		{
			const FVector Origin = Points[0];
			FVector Near = Points[1], Far = Near;
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				Mark(Visual, Points[Index]);
				const double Distance = FVector::DistSquared(Origin, Points[Index]);
				if (Distance < FVector::DistSquared(Origin, Near)) Near = Points[Index];
				if (Distance > FVector::DistSquared(Origin, Far)) Far = Points[Index];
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
					FVector(BellRadius / 45.f, BellRadius / 45.f, 1.f)), Visual);
				return;
			}

			// Converge on the first hit, then pierce straight to the last. A single line from
			// the raised staff to the far target would pass over the nearer impact.
			const FVector Ray = Near - Origin;
			FVector Start = Origin + Ray.GetSafeNormal() * FMath::Min(40., Ray.Size() * .5);
			auto* Staff = DrawnStaff(Owner);
			if (Staff && !ReadGem(*Staff, Origin, Near, Start)) Staff = nullptr;
			if (FVector::DistSquared(Start, Near) >= 1.)
			{
				auto* Strip = Plane(Mesh, BeamTransform(Owner, Visual, Start, Near), Visual);
				// The staff recoils while the flash fades. Only the near end follows the weapon.
				if (Staff) Staff->TransformUpdated.AddWeakLambda(Strip,
					[Strip, Visual, Origin, Near](USceneComponent* Updated, EUpdateTransformFlags, ETeleportType)
					{
						auto* Caster = Strip->GetOwner();
						FVector Gem;
						if (Strip->IsRegistered() && IsValid(Caster) && DrawnStaff(*Caster) == Updated
							&& ReadGem(*Updated, Origin, Near, Gem))
							Strip->SetWorldTransform(BeamTransform(*Caster, Visual, Gem, Near));
					});
			}
			if (Visual == EVisual::Judgment && FVector::DistSquared(Near, Far) >= 1.)
				Plane(Mesh, BeamTransform(Owner, Visual, Near, Far), Visual);
		}

		static FTransform BeamTransform(const AActor& Caster, EVisual Visual, const FVector& Start, const FVector& End)
		{
			const FVector Axis = End - Start;
			const FVector Center = (Start + End) * .5;
			const bool bJudgment = Visual == EVisual::Judgment;
			// One ribbon facing the viewer keeps the filaments separated at oblique angles.
			const auto* Game = Caster.GetGameInstance();
			const auto* PC = Game ? Game->GetFirstLocalPlayerController() : nullptr;
			const FVector Normal = PC && PC->PlayerCameraManager
				? PC->PlayerCameraManager->GetCameraLocation() - Center : FVector::UpVector;
			const FQuat Along = FRotationMatrix::MakeFromXZ(Axis, Normal.IsNearlyZero() ? FVector::UpVector : Normal).ToQuat();
			return FTransform(Along, Center, FVector(Axis.Size() / 100., bJudgment ? 1.12 : .76, 1.));
		}
	};
}

void GatherRPGPilgrimPresentation(FName ClassId, TSet<FSoftObjectPath>& Paths)
{
	if (ClassId != TEXT("PilgrimCleric") || !FApp::CanEverRender()) return;
	Paths.Add(FSoftObjectPath(LightPath));
	Paths.Add(FSoftObjectPath(PlanePath));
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
	const TSoftObjectPtr<UMaterialInterface> Light{ FSoftObjectPath(LightPath) };
	const TSoftObjectPtr<UStaticMesh> Plane{ FSoftObjectPath(PlanePath) };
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
			const float Height = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			FX.Mark(Visual, FVector(0, 0, Height + 40.f));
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
