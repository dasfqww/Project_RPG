#include "Item/RPGBowSnareTrap.h"

#include "Ability/Skill/RPGBowSnareTrapAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/Controller.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "RPGGameplayTags.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGSkillDefinition.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowSnareTrap)

namespace
{
	constexpr float SnareRadius = 140.f;
}

ARPGBowSnareTrap::ARPGBowSnareTrap()
{
	bReplicates = true;
	InitialLifeSpan = 6.f;
	auto* Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundRune"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TrapOrigin")));
	Visual->SetupAttachment(GetRootComponent());
	// M_AstralSnare draws its rim at UV radius .45 on a 100 cm plane.
	Visual->SetRelativeScale3D(FVector(SnareRadius / 45.f, SnareRadius / 45.f, 1.f));
	Visual->SetCanEverAffectNavigation(false);
	Visual->bReceivesDecals = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Effects/SkillSignals/M_AstralSnare.M_AstralSnare"));
	Visual->SetStaticMesh(Mesh.Object);
	if (Glow.Succeeded()) Visual->SetMaterial(0, Glow.Object);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetGenerateOverlapEvents(false);
	Visual->SetCastShadow(false);
	SetActorEnableCollision(false);
}

void ARPGBowSnareTrap::Initialize(URPGBowSnareTrapAbility& Ability, ARPGPlayerWeapon& Weapon,
	FGameplayAbilitySpecHandle Grant, const FGameplayEffectSpecHandle& Damage,
	const FRPGSkillSecurityProfile& Limits, const FRPGAdditionalDebuffSettings& Effects)
{
	auto* Source = GetInstigator();
	if (!HasAuthority() || !Source || Source != Weapon.GetOwner()) return;
	SourceLife = FRPGApprovedHitContext(Source, Source);
	SourceController = Source->GetController();
	SourceBow = &Weapon;
	Definition = Ability.GetSkillDefinition();
	SkillClass = Ability.GetClass();
	GrantHandle = Grant;
	DamageSpec = Damage;
	Security = Limits;
	Debuffs = Effects;
	// Only encounters already active at deployment can receive this delayed game hit.
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		const auto* Boss = It->FindComponentByClass<URPGBossAIComponent>();
		auto* Threat = It->FindComponentByClass<URPGBossThreatComponent>();
		if (Boss && Threat && Boss->GetBossState().EncounterState == ERPGBossEncounterState::InCombat)
			Encounters.Add(Threat, Boss->GetBossState().EncounterId);
	}
}

void ARPGBowSnareTrap::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer && FApp::CanEverRender())
	{
		if (auto* Visual = FindComponentByClass<UStaticMeshComponent>())
			if (auto* Rune = Visual->CreateDynamicMaterialInstance(0))
				Rune->SetScalarParameterValue(TEXT("Born"), GetWorld()->GetTimeSeconds());
	}
	if (HasAuthority())
		GetWorldTimerManager().SetTimer(CheckTimer, this, &ThisClass::CheckForOpponent, .1f, true, .4f);
}

void ARPGBowSnareTrap::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	Super::EndPlay(Reason);
}

bool ARPGBowSnareTrap::HasCurrentOwner() const
{
	auto* Pawn = GetInstigator();
	const auto* Skill = Definition.Get();
	if (!HasAuthority() || !SourceLife.IsCurrent(Pawn, Pawn) || !SourceController.IsValid()
		|| Pawn->GetController() != SourceController.Get() || !SourceBow.IsValid() || !Skill || !SkillClass.IsValid())
		return false;
	const auto* Equipment = Pawn->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	FRPGEquipmentSnapshot Snapshot;
	return Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		&& Snapshot.EquippedActor == SourceBow.Get() && SourceBow->GetOwner() == Pawn
		&& RPGClassSkillEligibility::CanActivate(Pawn, Skill->SkillTag, Skill, SkillClass.Get(), GrantHandle);
}

void ARPGBowSnareTrap::CheckForOpponent()
{
	if (bSpent) return;
	if (!HasCurrentOwner()) { Destroy(); return; }
	const FVector Center = GetActorLocation() + FVector(0.f, 0.f, 45.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BowSnare), false, GetInstigator());
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(SourceBow.Get());
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(SnareRadius), Params);
	APawn* Nearest = nullptr;
	UPrimitiveComponent* NearestComponent = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (const auto& Overlap : Overlaps)
	{
		auto* Pawn = Cast<APawn>(Overlap.GetActor());
		if (!IsValid(Pawn) || !URPGCombatFunctionLibrary::IsTargetPawnHostile(GetInstigator(), Pawn)) continue;
		const double Distance = FVector::DistSquared(Center, Pawn->GetActorLocation());
		if (Distance >= BestDistance) continue;
		const FRPGApprovedHitContext Life(GetInstigator(), Pawn);
		if (!Life.IsCurrent(GetInstigator(), Pawn)) continue;
		FCollisionQueryParams Sight = Params;
		Sight.AddIgnoredActor(Pawn);
		if (GetWorld()->LineTraceTestByChannel(Center, Pawn->GetActorLocation(), ECC_Visibility, Sight)) continue;
		Nearest = Pawn;
		NearestComponent = Overlap.GetComponent();
		BestDistance = Distance;
	}
	if (!Nearest) return;
	bSpent = true;
	const FHitResult Hit(Nearest, NearestComponent, Nearest->GetActorLocation(), FVector::UpVector);
	ApplyTo(*Nearest, Hit);
	Destroy();
}

bool ARPGBowSnareTrap::ApplyTo(APawn& Target, const FHitResult& Hit)
{
	auto* Source = GetInstigator();
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)
		|| !DamageSpec.IsValid() || !Security.IsValid()) return false;
	FRPGApprovedHitContext Life(Source, &Target);
	bool bApplied = false;
	auto* Threat = Target.FindComponentByClass<URPGBossThreatComponent>();
	const auto* Boss = Target.FindComponentByClass<URPGBossAIComponent>();
	if (Threat || Boss)
	{
		const int32* Encounter = Encounters.Find(Threat);
		float HealthDamage = 0.f;
		bool bAdded = false;
		if (!Boss || !Threat || !Encounter || *Encounter <= 0) return false;
		bApplied = Threat->ApplyDamageFromServerHit(Source, Hit, DamageSpec, *Encounter, Security, HealthDamage, bAdded);
		if (!IsValid(Boss) || Boss->GetBossState().EncounterId != *Encounter
			|| Boss->GetBossState().EncounterState != ERPGBossEncounterState::InCombat) return bApplied;
	}
	else
	{
		bApplied = URPGAbilityFunctionLibrary::ApplyGameplayEffectSpecHandleToServerHit(Source, Hit, DamageSpec, Security);
	}
	if (bApplied && IsValid(this) && Life.IsCurrent(Source, &Target) && HasCurrentOwner())
	{
		if (auto* Control = Target.FindComponentByClass<URPGCombatControlComponent>())
			Control->ApplyApprovedDamageAdditionalDebuff(Source, Hit, FGuid::NewGuid(), ERPGCombatEffectKind::Root, Debuffs);
	}
	return bApplied;
}
