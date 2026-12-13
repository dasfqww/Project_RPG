#include "Item/RPGElementSpell.h"

#include "Ability/Player/RPGFireBoltAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RPGGameplayTags.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGElementSpell)

namespace
{
	constexpr float WaveRadius = 450.f;
	constexpr float ZoneRadius = 250.f;
	constexpr float FusionRadius = 240.f;
	constexpr int32 PulseTargetLimit = 12;
}

ARPGPlayerWeapon* FRPGElementCast::FindStaff(AActor* Avatar, FGameplayAbilitySpecHandle Grant)
{
	if (!IsValid(Avatar)) return nullptr;
	const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Avatar);
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Grant) : nullptr;
	auto* Staff = Spec && !Spec->PendingRemove ? Cast<ARPGPlayerWeapon>(Spec->SourceObject.Get()) : nullptr;
	const auto* Equipment = Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	FRPGEquipmentSnapshot Snapshot;
	return IsValid(Staff) && Staff->GetOwner() == Avatar && Staff->GetWeaponType() == ERPGGladiatorWeaponType::Staff
		&& Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		&& Snapshot.EquippedActor == Staff ? Staff : nullptr;
}

FRPGElementCast::FRPGElementCast(APawn& Source, ARPGPlayerWeapon& Staff, FGameplayAbilitySpecHandle Grant)
	: Lifetime(&Source, &Source), Weapon(&Staff), Controller(Source.GetController()), Handle(Grant)
{
	for (TActorIterator<APawn> It(Source.GetWorld()); It; ++It)
	{
		const auto* Boss = It->FindComponentByClass<URPGBossAIComponent>();
		auto* Threat = It->FindComponentByClass<URPGBossThreatComponent>();
		if (Boss && Threat && Boss->GetBossState().EncounterState == ERPGBossEncounterState::InCombat)
			Encounters.Add(Threat, Boss->GetBossState().EncounterId);
	}
}

bool FRPGElementCast::IsCurrent(APawn* Source) const
{
	return Lifetime.IsCurrent(Source, Source) && Controller.IsValid() && Source->GetController() == Controller.Get()
		&& Weapon.IsValid() && FindStaff(Source, Handle) == Weapon.Get();
}

ARPGElementSpell::ARPGElementSpell()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SpellOrigin")));
	Crystals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpellBoundary"));
	Crystals->SetupAttachment(GetRootComponent());
	Crystals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Crystals->SetGenerateOverlapEvents(false);
	Crystals->SetCanEverAffectNavigation(false);
	Crystals->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Crystals->SetStaticMesh(Cone.Object);
	Crystals->SetMaterial(0, Surface.Object);
	FireFX = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Effects/Packs/MixedVFX/Particles/Fires/NS_BigFire.NS_BigFire")));
	FusionFX = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/Effects/Packs/MixedVFX/Particles/Explosions/NS_ExplosionGroundMedium.NS_ExplosionGroundMedium")));
}

void ARPGElementSpell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ARPGElementSpell, Spell, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARPGElementSpell, SpearLength, COND_InitialOnly);
}

void ARPGElementSpell::Release(APawn& Source, const FRPGElementCast& Cast, ERPGElementSpell Kind,
	const FTransform& Placement, const FGameplayEffectSpecHandle& DamageSpec)
{
	if (!Cast.IsCurrent(&Source) || !DamageSpec.IsValid() || Placement.ContainsNaN()) return;
	const bool bExplosion = Kind == ERPGElementSpell::Fusion;
	const float Extra = Cast.Weapon->PlayerWeaponData.WeaponBaseDamage.GetValueAtLevel(DamageSpec.Data->GetLevel()) * .8f;
	if (bExplosion && (!FMath::IsFinite(Extra) || Extra <= 0.f)) return;
	auto* Effect = Source.GetWorld()->SpawnActorDeferred<ARPGElementSpell>(StaticClass(), Placement, &Source,
		&Source, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Effect) return;
	Effect->Spell = Kind;
	Effect->Origin = Cast;
	Effect->Damage = FGameplayEffectSpecHandle(new FGameplayEffectSpec(*DamageSpec.Data));
	if (bExplosion)
	{
		Effect->Damage.Data->SetSetByCallerMagnitude(RPGGameplayTags::Shared_SetByCaller_BaseDamage, Extra);
	}
	else
	{
		Effect->bFused = URPGFireBoltAbility::AdvanceFusion(Source, *Cast.Weapon.Get(), Kind == ERPGElementSpell::FireZone);
	}
	if (Kind == ERPGElementSpell::IceSpear)
	{
		Effect->SpearLength = 1500.f;
		const FVector Start = Placement.GetLocation();
		const FVector End = Start + Placement.GetUnitAxis(EAxis::X) * Effect->SpearLength;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ElementIceSpear), false, &Source);
		Params.AddIgnoredActor(Cast.Weapon.Get());
		FHitResult Barrier;
		if (Source.GetWorld()->LineTraceSingleByObjectType(Barrier, Start, End,
			FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Effect->SpearLength = Barrier.Distance;
		FCollisionResponseParams Cover;
		Cover.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		if (Source.GetWorld()->LineTraceSingleByChannel(Barrier, Start, End, ECC_Visibility, Params, Cover))
			Effect->SpearLength = FMath::Min(Effect->SpearLength, Barrier.Distance);
	}
	Effect->FinishSpawning(Placement);
}

void ARPGElementSpell::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer && FApp::CanEverRender()) StartVisuals();
	if (!HasAuthority()) return;
	const bool bZone = Spell == ERPGElementSpell::FireZone;
	SetLifeSpan(bZone ? 3.9f : .85f);
	if (bZone) GetWorldTimerManager().SetTimer(PulseTimer, this, &ThisClass::Pulse, 1.f, true);
	Pulse();
}

void ARPGElementSpell::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(PulseTimer);
	if (VisualLoad) VisualLoad->CancelHandle();
	VisualLoad.Reset();
	// A looping fire system never reaches the auto-destroy completion event on its own.
	if (auto* System = FindComponentByClass<UNiagaraComponent>()) System->DeactivateImmediate();
	Super::EndPlay(Reason);
}

void ARPGElementSpell::Pulse()
{
	auto* Source = GetInstigator();
	if (!HasAuthority() || !Damage.IsValid() || !Origin.IsCurrent(Source)) { Destroy(); return; }
	if (++Pulses >= 4) GetWorldTimerManager().ClearTimer(PulseTimer);
	const bool bSpear = Spell == ERPGElementSpell::IceSpear;
	const bool bZone = Spell == ERPGElementSpell::FireZone;
	FRPGHitQueryContext Query;
	Query.SourceActor = Source;
	Query.QueryTransform = GetActorTransform();
	if (bZone) Query.QueryTransform.AddToTranslation(FVector(0, 0, 50));
	auto& Shape = Query.Profile.Shape;
	Shape.Type = bSpear ? ERPGHitQueryShape::LineSweep : ERPGHitQueryShape::Sphere;
	Shape.Length = SpearLength;
	Shape.Radius = bSpear ? 45.f : bZone ? ZoneRadius : Spell == ERPGElementSpell::FrostWave ? WaveRadius : FusionRadius;
	Query.Profile.Filter.MaxResults = PulseTargetLimit;
	// Piercing through other pawns requires a separate cover trace to each candidate.
	Query.Profile.Filter.bRequireLineOfSight = !bSpear;
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Invincible);
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Death);
	Query.IgnoredActors.Add(Origin.Weapon.Get());
	TArray<FRPGHitQueryResult> Hits;
	auto* Queries = GetWorld()->GetSubsystem<URPGHitQuerySubsystem>();
	if (!Queries || (bSpear && SpearLength <= 0.f)) return;
	Queries->ExecuteHitQuery(Query, Hits);
	FVector Center = Query.QueryTransform.GetLocation();
	if (bSpear)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ElementSpearCover), false, Source);
		Params.AddIgnoredActor(Origin.Weapon.Get());
		FCollisionResponseParams Cover;
		Cover.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		Hits.RemoveAll([&](const FRPGHitQueryResult& Hit)
		{
			return GetWorld()->LineTraceTestByChannel(Center, Hit.QueryPoint, ECC_Visibility, Params, Cover);
		});
		Center = Hits.IsEmpty() ? Center + GetActorForwardVector() * SpearLength : Hits[0].QueryPoint;
	}
	for (const auto& Hit : Hits)
	{
		if (IsActorBeingDestroyed() || !Origin.IsCurrent(Source)) return;
		ApplyHit(*Source, Hit.HitResult);
	}
	// A field can only consume one fusion, even when its later pulses hit new targets.
	if (bFused && !IsActorBeingDestroyed() && Origin.IsCurrent(Source))
	{
		bFused = false;
		Release(*Source, Origin, ERPGElementSpell::Fusion, FTransform(Center), Damage);
	}
}

void ARPGElementSpell::ApplyHit(APawn& Source, const FHitResult& Hit)
{
	auto* Target = Cast<APawn>(Hit.GetActor());
	if (!IsValid(Target)) return;
	const FRPGApprovedHitContext Life(&Source, Target);
	if (!Life.IsCurrent(&Source, Target)) return;
	FRPGSkillSecurityProfile Limits;
	Limits.MaximumTargetsPerQuery = PulseTargetLimit;
	Limits.MaximumHitsPerActivation = PulseTargetLimit * (Spell == ERPGElementSpell::FireZone ? 4 : 1);
	Limits.MaximumServerHitDistance = 3500.f;
	FGameplayEffectSpecHandle Spec(new FGameplayEffectSpec(*Damage.Data));
	auto Context = Damage.Data->GetContext().Duplicate();
	Context.AddHitResult(Hit, true);
	Spec.Data->SetContext(Context);
	const auto* Boss = Target->FindComponentByClass<URPGBossAIComponent>();
	auto* Threat = Target->FindComponentByClass<URPGBossThreatComponent>();
	if (Threat || Boss)
	{
		const auto* Encounter = Origin.Encounters.Find(Threat);
		float HealthDamage = 0.f;
		bool bThreatAdded = false;
		if (!Boss || !Threat || !Encounter || *Encounter <= 0
			|| !Threat->ApplyDamageFromServerHit(&Source, Hit, Spec, *Encounter, Limits, HealthDamage, bThreatAdded)
			|| !IsValid(Boss) || Boss->GetBossState().EncounterId != *Encounter
			|| Boss->GetBossState().EncounterState != ERPGBossEncounterState::InCombat) return;
	}
	else if (!URPGAbilityFunctionLibrary::ApplyGameplayEffectSpecHandleToServerHit(&Source, Hit, Spec, Limits))
		return;

	if (Spell != ERPGElementSpell::FrostWave || !Life.IsCurrent(&Source, Target) || !Origin.IsCurrent(&Source)) return;
	if (auto* Control = Target->FindComponentByClass<URPGCombatControlComponent>())
	{
		FRPGSlowSettings Slow;
		Slow.Percent = 40.f;
		Slow.Duration = 3.f;
		Control->ApplyApprovedDamageSlow(&Source, Hit, FGuid::NewGuid(), Slow);
	}
}

void ARPGElementSpell::StartVisuals()
{
	const bool bZone = Spell == ERPGElementSpell::FireZone;
	const bool bFusion = Spell == ERPGElementSpell::Fusion;
	if (auto* Material = Crystals->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), bZone ? FLinearColor(1.f, .15f, .02f)
			: bFusion ? FLinearColor(1.f, .32f, .85f) : FLinearColor(.08f, .74f, 1.f));
	}
	if (Spell == ERPGElementSpell::IceSpear)
	{
		Crystals->AddInstance(FTransform(FRotator(-90, 0, 0), FVector(SpearLength * .5f, 0, 0),
			FVector(.25f, .25f, FMath::Max(.01f, SpearLength / 100.f))));
	}
	else
	{
		const float Radius = bZone ? ZoneRadius : bFusion ? FusionRadius : WaveRadius;
		for (int32 Index = 0; Index < 32; ++Index)
		{
			const float Angle = Index * 11.25f;
			const float Height = Index % 2 ? 40.f : 75.f;
			const FVector Base = FRotator(0, Angle, 0).Vector() * (Radius - 15.f);
			Crystals->AddInstance(FTransform(FRotator(-22.f, Angle, 0), Base + FVector(0, 0, Height * .45f),
				FVector(.18f, .27f, Height / 100.f)));
		}
		if (Spell == ERPGElementSpell::FrostWave) Crystals->SetRelativeLocation(FVector(0, 0, -82));
	}
	if (!bZone)
	{
		SetActorTickEnabled(true);
		Tick(0.f);
	}
	if (!bZone && !bFusion) return;
	const auto System = bZone ? FireFX : FusionFX;
	VisualLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(System.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, System]()
		{
			if (!HasActorBegunPlay() || IsActorBeingDestroyed() || !System.IsValid()) return;
			UNiagaraFunctionLibrary::SpawnSystemAttached(System.Get(), GetRootComponent(), NAME_None, FVector::ZeroVector,
				FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
		}));
}

void ARPGElementSpell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Elapsed = GetGameTimeSinceCreation();
	const float Fade = FMath::Clamp((.8f - Elapsed) / .4f, .001f, 1.f);
	if (Spell == ERPGElementSpell::IceSpear)
		Crystals->SetRelativeScale3D(FVector(1.f, Fade, Fade));
	else
	{
		const float Radius = FMath::Clamp(Elapsed / .24f, .05f, 1.f);
		Crystals->SetRelativeScale3D(FVector(Radius, Radius, Fade));
	}
}
