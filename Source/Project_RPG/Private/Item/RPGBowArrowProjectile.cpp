#include "Item/RPGBowArrowProjectile.h"

#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Materials/MaterialInterface.h"
#include "RPGGameplayTags.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowArrowProjectile)

ARPGBowArrowProjectile::ARPGBowArrowProjectile()
{
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 1.f;
	ProjectileMovementComp->InitialSpeed = 2200.f;
	ProjectileMovementComp->MaxSpeed = 2200.f;
	ProjectileMovementComp->bRotationFollowsVelocity = true;
	ProjectileCollisionBox->InitBoxExtent(FVector(12.f, 5.f, 5.f));
	ProjectileCollisionBox->SetCollisionObjectType(ECC_WorldDynamic);
	ProjectileCollisionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	SecurityProfile.MaximumServerHitDistance = 3500.f;
	SecurityProfile.MaximumTargetsPerQuery = 1;
	SecurityProfile.MaximumHitsPerActivation = 1;

	// Intentionally abstract, non-physical fantasy tracer silhouette.
	ShotVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShotVisual"));
	ShotVisual->SetupAttachment(GetRootComponent());
	ShotVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShotVisual->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ShotVisual->SetStaticMesh(Mesh.Object);
	ShotVisual->SetRelativeScale3D(FVector(.42f, .045f, .045f));
	ShotVisual->SetCastShadow(false);
	// Independent emissive fantasy presentation. No collision, speed, or hit
	// settings are changed by the visual treatment.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(
		TEXT("/Game/Effects/Bow/M_BowShotGlow.M_BowShotGlow"));
	if (Glow.Succeeded()) ShotVisual->SetMaterial(0, Glow.Object);
}

void ARPGBowArrowProjectile::InitializeShot(APawn& Source, ARPGPlayerWeapon& Weapon, FGameplayAbilitySpecHandle Handle,
	const FGameplayEffectSpecHandle& DamageSpec)
{
	if (!Source.HasAuthority() || GetInstigator() != &Source) return;
	SourceLifetime = FRPGApprovedHitContext(&Source, &Source);
	ShotWeapon = &Weapon;
	ShotController = Source.GetController();
	GrantHandle = Handle;
	ProjectileDamageEffectSpecHandle = DamageSpec;
	for (TActorIterator<APawn> It(Source.GetWorld()); It; ++It)
	{
		const auto* Boss = It->FindComponentByClass<URPGBossAIComponent>();
		auto* Threat = It->FindComponentByClass<URPGBossThreatComponent>();
		if (Boss && Threat && Boss->GetBossState().EncounterState == ERPGBossEncounterState::InCombat)
			BossEncounters.Add(Threat, Boss->GetBossState().EncounterId);
	}
}

void ARPGBowArrowProjectile::BeginPlay()
{
	if (HasAuthority())
	{
		ProjectileCollisionBox->IgnoreActorWhenMoving(GetInstigator(), true);
		if (auto* Weapon = ShotWeapon.Get()) ProjectileCollisionBox->IgnoreActorWhenMoving(Weapon, true);
	}
	else
	{
		SetActorEnableCollision(false);
		ProjectileMovementComp->Deactivate();
	}
	Super::BeginPlay();
}

bool ARPGBowArrowProjectile::ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit)
{
	auto* Source = GetInstigator();
	auto* Weapon = ShotWeapon.Get();
	const auto* ASC = IsValid(Source) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Source) : nullptr;
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(GrantHandle) : nullptr;
	const auto* Equipment = IsValid(Source) ? Source->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	if (!HasAuthority() || !IsValid(Target) || !SourceLifetime.IsCurrent(Source, Source) || !ShotController.IsValid()
		|| Source->GetController() != ShotController.Get() || !IsValid(Weapon) || !Spec || Spec->PendingRemove || Spec->SourceObject.Get() != Weapon
		|| !Equipment || !Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot) || Snapshot.EquippedActor != Weapon
		|| !ProjectileDamageEffectSpecHandle.IsValid())
		return false;
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;

	if (auto* Threat = Target->FindComponentByClass<URPGBossThreatComponent>())
	{
		const int32* Encounter = BossEncounters.Find(Threat);
		float HealthDamage = 0.f;
		bool bThreatAdded = false;
		return Encounter && *Encounter > 0 && Threat->ApplyDamageFromServerHit(Source, ServerHit,
			ProjectileDamageEffectSpecHandle, *Encounter, SecurityProfile, HealthDamage, bThreatAdded);
	}
	return Super::ApplyDamageFromImpact(Target, ServerHit);
}
