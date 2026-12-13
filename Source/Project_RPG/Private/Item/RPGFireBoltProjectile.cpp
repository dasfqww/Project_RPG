#include "Item/RPGFireBoltProjectile.h"

#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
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
	FireCore->SetRelativeScale3D(FVector(.26f, .18f, .18f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	FireCore->SetStaticMesh(Sphere.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	FireCore->SetMaterial(0, Surface.Object);
	ProjectileNiagaraComponent->SetupAttachment(FireOrigin);
	ProjectileNiagaraComponent->SetAutoActivate(false);
	FlameEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/RPGEffects/ParticlesNiagara/Mage/Fireball/NS_Mage_Fireball.NS_Mage_Fireball")));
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

void ARPGFireBoltProjectile::BeginPlay()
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
	if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender() || IsActorBeingDestroyed()) return;

	if (auto* Surface = FireCore->CreateDynamicMaterialInstance(0))
		Surface->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .25f, .025f));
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
	// Keep the core visible while the optional effect streams, even on the first shot.
	FlameLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(FlameEffect.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			if (!HasActorBegunPlay() || IsActorBeingDestroyed()) return;
			if (auto* System = FlameEffect.Get())
			{
				ProjectileNiagaraComponent->SetAsset(System);
				ProjectileNiagaraComponent->Activate(true);
			}
		}));
}

void ARPGFireBoltProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (FlameLoad)
	{
		FlameLoad->CancelHandle();
		FlameLoad.Reset();
	}
	Super::EndPlay(EndPlayReason);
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
	auto* Weapon = ShotWeapon.Get();
	const auto* ASC = IsValid(Source) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Source) : nullptr;
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(GrantHandle) : nullptr;
	const auto* Equipment = IsValid(Source) ? Source->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	if (!HasAuthority() || !IsValid(Target) || !SourceLifetime.IsCurrent(Source, Source) || !ShotController.IsValid()
		|| Source->GetController() != ShotController.Get() || !IsValid(Weapon) || Weapon->GetOwner() != Source
		|| Weapon->GetWeaponType() != ERPGGladiatorWeaponType::Staff
		|| !Spec || Spec->PendingRemove || Spec->SourceObject.Get() != Weapon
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
	if (Target->FindComponentByClass<URPGBossAIComponent>()) return false;
	return Super::ApplyDamageFromImpact(Target, ServerHit);
}
