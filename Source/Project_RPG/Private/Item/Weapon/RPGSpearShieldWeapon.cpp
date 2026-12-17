#include "Item/Weapon/RPGSpearShieldWeapon.h"

#include "Ability/Player/RPGSpearTechniques.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Components/CapsuleComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearShieldWeapon)

ARPGSpearShieldWeapon::ARPGSpearShieldWeapon()
{
	WeaponType = ERPGGladiatorWeaponType::SpearShield;
	WeaponHandType = EWeaponHandType::TwoHand;
	DrawnPresentationSocket = TEXT("hand_r");
	bUseLegacyStowMontage = false;
	ShieldMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMesh"));
	ShieldMesh->SetupAttachment(GetRootComponent());
	ShieldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMesh->SetGenerateOverlapEvents(false);

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SignalPlane = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Plane.Plane")));
	FormationMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/Effects/SkillSignals/M_KnightFormation.M_KnightFormation")));
	GlintMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/Effects/SkillSignals/M_LanceGlint.M_LanceGlint")));
}

void ARPGSpearShieldWeapon::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return;
	const TArray<FSoftObjectPath> Paths = {
		SignalPlane.ToSoftObjectPath(), FormationMaterial.ToSoftObjectPath(), GlintMaterial.ToSoftObjectPath()
	};
	SignalLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::PrepareSignals));
}

void ARPGSpearShieldWeapon::PrepareSignals()
{
	if (!HasActorBegunPlay() || IsActorBeingDestroyed()) return;
	auto Prepare = [](UPrimitiveComponent* Signal, USceneComponent* Parent)
	{
		Signal->SetupAttachment(Parent);
		Signal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Signal->SetGenerateOverlapEvents(false);
		Signal->SetCanEverAffectNavigation(false);
		Signal->SetCastShadow(false);
		Signal->bReceivesDecals = false;
		Signal->SetVisibility(false);
	};
	if (SignalPlane.IsValid() && FormationMaterial.IsValid())
	{
		using Barrier = URPGSpearBarrierAbility;
		Formation = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Prepare(Formation, WeaponMesh);
		Formation->SetAbsolute(true, true, true);
		Formation->SetStaticMesh(SignalPlane.Get());
		Formation->SetMaterial(0, FormationMaterial.Get());
		// The border is at UV 0.05 and 0.95 on a 100 cm plane.
		constexpr float BorderRadius = 45.f;
		Formation->SetRelativeScale3D(FVector((Barrier::Front - Barrier::Rear) * .5f / BorderRadius,
			Barrier::HalfWidth / BorderRadius, 1.f));
		Formation->RegisterComponent();
	}
	if (GlintMaterial.IsValid())
	{
		auto MakeGlint = [&](UStaticMeshComponent* Part, UMaterialInterface* Material, float Size)
		{
			auto* Glint = NewObject<UMaterialBillboardComponent>(this, NAME_None, RF_Transient);
			Prepare(Glint, Part);
			const auto Bounds = Part->GetStaticMesh()->GetBoundingBox();
			Glint->SetRelativeLocation(FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z));
			Glint->AddElement(Material, nullptr, false, Size, Size, nullptr);
			Glint->RegisterComponent();
			return Glint;
		};
		if (WeaponMesh->GetStaticMesh())
		{
			auto* Tip = UMaterialInstanceDynamic::Create(GlintMaterial.Get(), this);
			Tip->SetVectorParameterValue(TEXT("GlintColor"), FLinearColor(6.f, 4.2f, 1.7f));
			SpearGlint = MakeGlint(WeaponMesh, Tip, 32.f);
		}
		if (ShieldMesh->GetStaticMesh())
		{
			auto* Guard = UMaterialInstanceDynamic::Create(GlintMaterial.Get(), this);
			Guard->SetVectorParameterValue(TEXT("GlintColor"), FLinearColor(.38f, .85f, 1.7f));
			ShieldGlint = MakeGlint(ShieldMesh, Guard, 18.f);
		}
	}
	SetActorTickEnabled(DrawnMesh.IsValid());
}

void ARPGSpearShieldWeapon::ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn)
{
	Super::ApplyCarryAttachment(Mesh, bDrawn);
	const FName Socket = bDrawn ? FName(TEXT("hand_l")) : StowedPresentationSocket;
	const FTransform& Offset = bDrawn ? ShieldDrawnOffset : ShieldStowedOffset;
	if (Mesh.DoesSocketExist(Socket)
		&& ShieldMesh->AttachToComponent(&Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket))
	{
		ShieldMesh->SetRelativeLocationAndRotation(Offset.GetTranslation(), Offset.GetRotation());
	}
	DrawnMesh = bDrawn ? &Mesh : nullptr;
	if (!bDrawn) HideSignals();
	SetActorTickEnabled(bDrawn && (Formation || SpearGlint || ShieldGlint));
}

void ARPGSpearShieldWeapon::HideSignals()
{
	if (Formation) Formation->SetVisibility(false);
	if (ShieldGlint) ShieldGlint->SetVisibility(false);
	if (SpearGlint) SpearGlint->SetVisibility(false);
}

void ARPGSpearShieldWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Read the montage that each peer is actually playing, including simulated proxies.
	auto* Mesh = DrawnMesh.Get();
	const auto* Character = Mesh ? Cast<ACharacter>(Mesh->GetOwner()) : nullptr;
	const auto* Anim = Character ? Mesh->GetAnimInstance() : nullptr;
	const auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!Montage || !Anim->Montage_IsPlaying(Montage) || IsHidden())
	{
		HideSignals();
		return;
	}

	using Barrier = URPGSpearBarrierAbility;
	static const FName BarrierName(TEXT("AM_SpearShieldBarrier"));
	static const FName GuardName(TEXT("AM_SpearShieldGuard"));
	static const FName CounterName(TEXT("AM_SpearShieldCounter"));
	const float Position = Anim->Montage_GetPosition(Montage);
	const FName Name = Montage->GetFName();
	const bool bBarrier = Name == BarrierName && Position >= 0.f && Position < Barrier::DurationSeconds;
	if (Formation)
	{
		if (bBarrier)
		{
			const FVector Feet = Character->GetActorLocation()
				- FVector::UpVector * (Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f);
			const auto& Floor = Character->GetCharacterMovement()->CurrentFloor;
			const FVector Normal = Floor.IsWalkableFloor() ? FVector(Floor.HitResult.ImpactNormal) : FVector::UpVector;
			const FQuat Facing = FRotationMatrix::MakeFromZX(Normal, Character->GetActorForwardVector()).ToQuat();
			Formation->SetWorldLocationAndRotation(Feet + Facing.GetForwardVector() * ((Barrier::Front + Barrier::Rear) * .5f),
				Facing);
		}
		Formation->SetVisibility(bBarrier);
	}
	if (ShieldGlint)
		ShieldGlint->SetVisibility(bBarrier || Name == GuardName || (Name == CounterName && Position <= .25f));
	// An anticipatory gleam at the tip, independent of whether the strike lands.
	// Each thrust in the flurry has its own contact notify.
	if (SpearGlint)
	{
		const bool bNearThrust = Montage->Notifies.ContainsByPredicate([Position](const FAnimNotifyEvent& Event)
		{
			const float Delta = Position - Event.GetTriggerTime();
			if (Delta < -.12f || Delta > .055f) return false;
			const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
			return Notify && Notify->GetNotifyName_Implementation() == TEXT("SpearShieldThrustHit");
		});
		SpearGlint->SetVisibility(bNearThrust);
	}
}

void ARPGSpearShieldWeapon::EndPlay(const EEndPlayReason::Type Reason)
{
	if (SignalLoad) SignalLoad->CancelHandle();
	SignalLoad.Reset();
	HideSignals();
	Super::EndPlay(Reason);
}
