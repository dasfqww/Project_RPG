#include "Item/RPGFireBoltProjectile.h"

#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Ability/Player/RPGFireBoltAbility.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "Item/RPGProjectileStreak.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Materials/MaterialInterface.h"
#include "RPGGameplayTags.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGFireBoltProjectile)

ARPGFireBoltProjectile::ARPGFireBoltProjectile()
{
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 1.2f;
	ProjectileMovementComp->InitialSpeed = 1800.f;
	ProjectileMovementComp->MaxSpeed = 1800.f;
	ProjectileMovementComp->bRotationFollowsVelocity = true;
	ProjectileCollisionBox->InitBoxExtent(FVector(9.f));
	ProjectileCollisionBox->SetCollisionObjectType(ECC_WorldDynamic);
	ProjectileCollisionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	SecurityProfile.MaximumServerHitDistance = 3500.f;
	SecurityProfile.MaximumTargetsPerQuery = 1;
	SecurityProfile.MaximumHitsPerActivation = 1;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	FireOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("FireOrigin"));
	FireOrigin->SetupAttachment(GetRootComponent());
	FireCore = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FireCore"));
	FireCore->SetupAttachment(FireOrigin);
	FireCore->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireCore->SetGenerateOverlapEvents(false);
	FireCore->SetCastShadow(false);
	FireCore->SetRelativeScale3D(FVector(.23f, .145f, .145f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	FireCore->SetStaticMesh(Sphere.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
		TEXT("/Game/Effects/SkillSignals/M_FireHeart.M_FireHeart"));
	FireCore->SetMaterial(0, Surface.Object);
	ProjectileNiagaraComponent->SetupAttachment(FireOrigin);
	ProjectileNiagaraComponent->SetAutoActivate(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flame(
		TEXT("/Game/Effects/SkillSignals/M_FirePlume.M_FirePlume"));
	RPGProjectileStreak::Create(*this, *FireOrigin, Flame.Object, 76.f, 41.f, 15.f);
	auto* Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	Light->SetupAttachment(FireOrigin);
	Light->SetCastShadows(false);
	Light->SetIntensity(750.f);
	Light->SetAttenuationRadius(175.f);
	Light->SetLightColor(FLinearColor(1.f, .19f, .025f));
}

void ARPGFireBoltProjectile::InitializeShot(APawn& Source, ARPGPlayerWeapon& Weapon, FGameplayAbilitySpecHandle Handle,
	const FGameplayEffectSpecHandle& DamageSpec)
{
	if (!Source.HasAuthority() || GetInstigator() != &Source) return;
	Origin = FRPGElementCast(Source, Weapon, Handle);
	ProjectileDamageEffectSpecHandle = DamageSpec;
	bFused = URPGFireBoltAbility::AdvanceFusion(Source, Weapon, true);
}

void ARPGFireBoltProjectile::BeginPlay()
{
	if (HasAuthority())
	{
		ProjectileCollisionBox->IgnoreActorWhenMoving(GetInstigator(), true);
		if (auto* Weapon = Origin.Weapon.Get()) ProjectileCollisionBox->IgnoreActorWhenMoving(Weapon, true);
	}
	else
	{
		SetActorEnableCollision(false);
		ProjectileMovementComp->Deactivate();
	}
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender() || IsActorBeingDestroyed()) return;

	if (const auto* Character = Cast<ACharacter>(GetInstigator()))
	{
		const auto* Mesh = Character->GetMesh();
		if (Mesh && Mesh->DoesSocketExist(TEXT("hand_l")))
		{
			// Only offset the presentation. The server collision sweep always originates inside the capsule.
			HandOffset = GetActorTransform().InverseTransformPositionNoScale(Mesh->GetSocketLocation(TEXT("hand_l")));
			if (!HandOffset.ContainsNaN() && HandOffset.SizeSquared() < FMath::Square(125.f))
			{
				FireOrigin->SetRelativeLocation(HandOffset);
				SetActorTickEnabled(true);
			}
		}
	}
}

void ARPGFireBoltProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	LaunchTime += DeltaSeconds;
	const float Alpha = FMath::Min(1.f, LaunchTime / .075f);
	FireOrigin->SetRelativeLocation(HandOffset * (1.f - Alpha));
	if (Alpha >= 1.f) SetActorTickEnabled(false);
}

bool ARPGFireBoltProjectile::ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit)
{
	auto* Source = GetInstigator();
	if (!HasAuthority() || !IsValid(Target) || !Origin.IsCurrent(Source) || !ProjectileDamageEffectSpecHandle.IsValid())
		return false;
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;

	const FVector Impact = Target->GetActorLocation();
	bool bApplied = false;
	if (auto* Threat = Target->FindComponentByClass<URPGBossThreatComponent>())
	{
		const int32* Encounter = Origin.Encounters.Find(Threat);
		float HealthDamage = 0.f;
		bool bThreatAdded = false;
		bApplied = Encounter && *Encounter > 0 && Threat->ApplyDamageFromServerHit(Source, ServerHit,
			ProjectileDamageEffectSpecHandle, *Encounter, SecurityProfile, HealthDamage, bThreatAdded);
	}
	else if (!Target->FindComponentByClass<URPGBossAIComponent>())
	{
		bApplied = Super::ApplyDamageFromImpact(Target, ServerHit);
	}
	if (bApplied && bFused && Origin.IsCurrent(Source))
	{
		bFused = false;
		ARPGElementSpell::Release(*Source, Origin, ERPGElementSpell::Fusion, FTransform(Impact), ProjectileDamageEffectSpecHandle);
	}
	return bApplied;
}
