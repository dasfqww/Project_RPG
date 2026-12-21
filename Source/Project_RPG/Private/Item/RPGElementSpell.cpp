#include "Item/RPGElementSpell.h"
#include "Progression/RPGIntroRescue.h"

#include "Ability/Player/RPGFireBoltAbility.h"
#include "Ability/RPGBossGrabAbility.h"
#include "Ability/Skill/RPGElementClassSkillAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Components/StaticMeshComponent.h"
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
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGSkillDefinition.h"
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
	if (!Spec || !Spec->Ability || Spec->PendingRemove || Spec->RemoveAfterActivation || ASC->GetAvatarActor() != Avatar) return nullptr;
	// Online spells retain the staff's basic firebolt grant across delayed impacts.
	// A removed weapon shortcut must never stand in for a class grant.
	const auto* Skills = Avatar->FindComponentByClass<URPGPlayerSkillComponent>();
	if (Skills && !Skills->IsConfigurationMutable() && Spec->Ability->GetClass() != URPGFireBoltAbility::StaticClass())
		return nullptr;
	auto* Staff = Cast<ARPGPlayerWeapon>(Spec->SourceObject.Get());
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
	if (!Lifetime.IsCurrent(Source, Source) || !Controller.IsValid() || Source->GetController() != Controller.Get()
		|| !Weapon.IsValid() || FindStaff(Source, Handle) != Weapon.Get()) return false;
	if (!ClassGrant.IsValid()) return true;
	const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Source);
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(ClassGrant) : nullptr;
	const auto* Spell = Spec ? Cast<URPGElementClassSkillAbility>(Spec->Ability.Get()) : nullptr;
	const auto* Definition = Spell ? Spell->GetSkillDefinition() : nullptr;
	return Definition && RPGClassSkillEligibility::CanActivate(Source, Definition->SkillTag,
		Definition, Spell->GetClass(), ClassGrant);
}

ARPGElementSpell::ARPGElementSpell()
{
	bReplicates = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SpellOrigin")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wave(
		TEXT("/Game/Effects/SkillSignals/M_RimeWave.M_RimeWave"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Zone(
		TEXT("/Game/Effects/SkillSignals/M_EmberField.M_EmberField"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lance(
		TEXT("/Game/Effects/SkillSignals/M_IceLance.M_IceLance"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fusion(
		TEXT("/Game/Effects/SkillSignals/M_FusionBurst.M_FusionBurst"));
	SignalPlane = Plane.Object;
	WaveMaterial = Wave.Object;
	ZoneMaterial = Zone.Object;
	LanceMaterial = Lance.Object;
	FusionMaterial = Fusion.Object;
	FireFX = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Effects/Packs/MixedVFX/Particles/Fires/NS_BigFire.NS_BigFire")));
	FusionFX = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/Effects/Packs/MixedVFX/Particles/Explosions/NS_ExplosionGroundSmall.NS_ExplosionGroundSmall")));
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
	// Ice spear sweeps immediately in BeginPlay. The rescue target accepts only
	// the original class activation's verified hit, never a second spell hit.
	if (Spell == ERPGElementSpell::IceSpear && Origin.ClassGrant.IsValid() && Target->IsA<ARPGIntroRescuePawn>())
	{
		auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Source);
		const auto* Grant = ASC ? ASC->FindAbilitySpecFromHandle(Origin.ClassGrant) : nullptr;
		auto* Skill = Grant ? Cast<URPGElementClassSkillAbility>(Grant->GetPrimaryInstance()) : nullptr;
		if (Skill && Origin.IsCurrent(&Source) && Origin.ClassActivation != 0
			&& Skill->GetSkillActivationSerial() == Origin.ClassActivation
			&& Skill->GetCastSkillTag() == FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.IceSpear")))
			Skill->ApplyClassStrike(Hit, Skill->GetActiveSkillSpec().BaseDamage);
		return;
	}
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
		const TWeakObjectPtr<URPGCombatContributionComponent> Rescue = Spell == ERPGElementSpell::IceSpear
			&& Origin.ClassGrant.IsValid() && Origin.ClassActivation != 0
			? URPGBossGrabAbility::FindRescueMeter(&Source, Target) : nullptr;
		const uint32 Generation = Rescue.IsValid() ? Rescue->GetContributionState().Generation : 0;
		const auto* Encounter = Origin.Encounters.Find(Threat);
		float HealthDamage = 0.f;
		bool bThreatAdded = false;
		if (!Boss || !Threat || !Encounter || *Encounter <= 0
			|| !Threat->ApplyDamageFromServerHit(&Source, Hit, Spec, *Encounter, Limits, HealthDamage, bThreatAdded)
			|| !IsValid(Boss) || Boss->GetBossState().EncounterId != *Encounter
			|| Boss->GetBossState().EncounterState != ERPGBossEncounterState::InCombat) return;
		// The spell has already applied its only hit. Credit only its original learned cast.
		if (Rescue.IsValid() && HealthDamage > 0.f && Life.IsCurrent(&Source, Target) && Origin.IsCurrent(&Source))
		{
			auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Source);
			const auto* Grant = ASC ? ASC->FindAbilitySpecFromHandle(Origin.ClassGrant) : nullptr;
			if (auto* Skill = Grant ? Cast<URPGElementClassSkillAbility>(Grant->GetPrimaryInstance()) : nullptr)
				Skill->ConfirmIceSpearRescue(&Source, Target, Origin.ClassActivation, Life, Rescue.Get(), Generation);
		}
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
	// Keep the silhouette visible on the release frame while the particles stream.
	// Each material animates from the local start time, without ticking the actor.
	auto Signal = [this](UMaterialInterface* Material, FVector Offset, FRotator Rotation, FVector Scale)
	{
		if (!Material || !SignalPlane) return;
		auto* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->SetStaticMesh(SignalPlane);
		Mesh->SetRelativeTransform(FTransform(Rotation, Offset, Scale));
		if (auto* Surface = Mesh->CreateDynamicMaterialInstance(0, Material))
			Surface->SetScalarParameterValue(TEXT("Born"), GetWorld()->GetTimeSeconds());
		Mesh->RegisterComponent();
	};

	if (Spell == ERPGElementSpell::IceSpear)
	{
		// Two crossed strips meet at the server's obstruction, never beyond it.
		if (SpearLength <= 0.f) return;
		const float Start = FMath::Min(55.f, SpearLength * .5f);
		const FVector Center((SpearLength + Start) * .5f, 0, 0);
		const FVector Scale((SpearLength - Start) / 100.f, .46f, 1.f);
		Signal(LanceMaterial, Center, FRotator::ZeroRotator, Scale);
		Signal(LanceMaterial, Center, FRotator(0, 0, 90), Scale);
		return;
	}

	const bool bZone = Spell == ERPGElementSpell::FireZone;
	const bool bFusion = Spell == ERPGElementSpell::Fusion;
	const float Radius = bZone ? ZoneRadius : bFusion ? FusionRadius : WaveRadius;
	FVector Offset = FVector::ZeroVector;
	FRotator Tilt = FRotator::ZeroRotator;
	{
		// Fusion may start at a fire pulse, a target, or a mid-air impact.
		// Ground only the ring. Leave the burst at the actual point of contact.
		FHitResult Ground;
		const FVector Center = GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ElementSignalFloor), false, GetInstigator());
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Center + FVector(0,0,8), Center - FVector(0,0,bZone ? 18 : 180),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params) && Ground.ImpactNormal.Z > .65f)
		{
			Offset.Z = Ground.ImpactPoint.Z + (bFusion ? 6.f : 4.f) - Center.Z;
			const FVector Normal = GetActorTransform().InverseTransformVectorNoScale(Ground.ImpactNormal);
			Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Normal).Rotator();
		}
	}
	// The outer stroke sits at UV radius .45 on a 100 cm plane.
	Signal(bZone ? ZoneMaterial.Get() : bFusion ? FusionMaterial.Get() : WaveMaterial.Get(),
		Offset, Tilt, FVector(Radius / 45.f, Radius / 45.f, 1.f));
	if (!bZone && !bFusion) return;
	const auto System = bZone ? FireFX : FusionFX;
	VisualLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(System.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, System, bFusion]()
		{
			if (!HasActorBegunPlay() || IsActorBeingDestroyed() || !System.IsValid()) return;
			if (bFusion && GetGameTimeSinceCreation() > .25f) return;
			UNiagaraFunctionLibrary::SpawnSystemAttached(System.Get(), GetRootComponent(), NAME_None, FVector::ZeroVector,
				FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
		}));
}
