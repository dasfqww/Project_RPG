#include "Component/Combat/RPGCombatStatusVFXComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGBaseCharacter.h"
#include "Combat/RPGDefenseReductionTypes.h"
#include "Combat/RPGDamageTakenIncreaseTypes.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"

namespace
{
	template<class T> void DestroyVisual(TObjectPtr<T>& Instance)
	{
		if (IsValid(Instance.Get())) Instance->DestroyComponent();
		Instance = nullptr;
	}
	template<class T> TSoftObjectPtr<T> Asset(const TCHAR* Path)
	{
		return TSoftObjectPtr<T>(FSoftObjectPath(Path));
	}
	float RadiusScale(const ACharacter& Character)
	{
		return FMath::Clamp(Character.GetCapsuleComponent()->GetScaledCapsuleRadius() / 42.f, .65f, 2.f);
	}
	FVector Feet(const ACharacter& Character)
	{
		return Character.GetActorLocation() - FVector(0., 0., Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f);
	}
}

URPGCombatStatusVFXComponent::URPGCombatStatusVFXComponent()
{
	SetIsReplicatedByDefault(false);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = .05f;
	BurnBody = Asset<UNiagaraSystem>(TEXT("/Game/Assets/Niagara/Rage/NS_SampleSKFire.NS_SampleSKFire"));
	DefenseBreak = Asset<UNiagaraSystem>(TEXT("/Game/Effects/Shields/NS_HolyShieldShards.NS_HolyShieldShards"));
	VulnerabilityImpact = Asset<UNiagaraSystem>(TEXT("/Game/MixedVFX/Particles/Projectiles/Hits/NS_CursedArrow_Hit.NS_CursedArrow_Hit"));
	MarkerMesh = Asset<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
	MarkerMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_StatusDebuffMark.M_StatusDebuffMark"));
	OptionalColdAura = Asset<UParticleSystem>(TEXT("/Game/InfinityBladeEffects/Effects/FX_Skill_Aura/P_AuraCircle_Ice_Base_01.P_AuraCircle_Ice_Base_01"));
}

void URPGCombatStatusVFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	Control = GetOwner()->FindComponentByClass<URPGCombatControlComponent>();
	if (!Control.IsValid()) return;

	Control->OnSlowStateChanged.AddUniqueDynamic(this, &ThisClass::OnSlowChanged);
	Control->OnBurnStateChanged.AddUniqueDynamic(this, &ThisClass::OnBurnChanged);
	LoadAssets();
	if (auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner()))
		InitializeWithAbilitySystem(*ASC);
	Refresh();
}

void URPGCombatStatusVFXComponent::LoadAssets()
{
	TArray<FSoftObjectPath> Paths;
	auto Add = [&Paths](const auto& Ref) { if (!Ref.IsNull()) Paths.AddUnique(Ref.ToSoftObjectPath()); };
	Add(BurnBody); Add(DefenseBreak); Add(VulnerabilityImpact); Add(MarkerMesh); Add(MarkerMaterial);
	if (FPackageName::DoesPackageExist(OptionalColdAura.ToSoftObjectPath().GetLongPackageName())) Add(OptionalColdAura);
	AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnAssetsLoaded));
	if (!AssetLoad.IsValid()) OnAssetsLoaded();
}

void URPGCombatStatusVFXComponent::OnAssetsLoaded()
{
	if (bEnding) return;
	bAssetsReady = true;
	Refresh();
}

void URPGCombatStatusVFXComponent::InitializeWithAbilitySystem(UAbilitySystemComponent& ASC)
{
	if (!HasBegunPlay() || bEnding || GetNetMode() == NM_DedicatedServer
		|| ASC.GetAvatarActor() != GetOwner()) return;
	if (BoundASC.Get() != &ASC)
	{
		UnbindASC();
		ResetPresentation();
		BoundASC = &ASC;
		DefenseTagHandle = ASC.RegisterGameplayTagEvent(RPGDefenseReduction::StatusTag()).AddUObject(this, &ThisClass::OnTagChanged);
		VulnerabilityTagHandle = ASC.RegisterGameplayTagEvent(RPGDamageTakenIncrease::StatusTag()).AddUObject(this, &ThisClass::OnTagChanged);
		DeathTagHandle = ASC.RegisterGameplayTagEvent(RPGGameplayTags::Shared_Status_Death).AddUObject(this, &ThisClass::OnTagChanged);
		HealthHandle = ASC.GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
	}
	Refresh();
}

void URPGCombatStatusVFXComponent::UnbindASC()
{
	if (auto* ASC = BoundASC.Get())
	{
		ASC->RegisterGameplayTagEvent(RPGDefenseReduction::StatusTag()).Remove(DefenseTagHandle);
		ASC->RegisterGameplayTagEvent(RPGDamageTakenIncrease::StatusTag()).Remove(VulnerabilityTagHandle);
		ASC->RegisterGameplayTagEvent(RPGGameplayTags::Shared_Status_Death).Remove(DeathTagHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).Remove(HealthHandle);
	}
	BoundASC.Reset();
}

void URPGCombatStatusVFXComponent::ResetPresentation()
{
	ClearEffects();
	bHaveRecovery = false;
	bHaveStatObservation = false;
	bDefenseObserved = bVulnerabilityObserved = false;
}

void URPGCombatStatusVFXComponent::ClearEffects()
{
	DestroyVisual(BurnInstance);
	DestroyVisual(ColdInstance);
	DestroyVisual(SlowMarker);
	DestroyVisual(DefenseMarker);
	DestroyVisual(VulnerabilityMarker);
	for (const auto& Entry : TransientEffects)
		if (auto* Effect = Entry.Component.Get()) Effect->DestroyComponent();
	TransientEffects.Reset();
}

void URPGCombatStatusVFXComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnding = true;
	if (AssetLoad) { AssetLoad->CancelHandle(); AssetLoad.Reset(); }
	if (auto* C = Control.Get())
	{

		C->OnSlowStateChanged.RemoveDynamic(this, &ThisClass::OnSlowChanged);
		C->OnBurnStateChanged.RemoveDynamic(this, &ThisClass::OnBurnChanged);
	}
	UnbindASC();
	ClearEffects();
	Super::EndPlay(Reason);
}

void URPGCombatStatusVFXComponent::OnTagChanged(FGameplayTag, int32) { Refresh(); }
void URPGCombatStatusVFXComponent::OnHealthChanged(const FOnAttributeChangeData&) { Refresh(); }
void URPGCombatStatusVFXComponent::OnSlowChanged(const FRPGSlowPresentationState&) { Refresh(); }
void URPGCombatStatusVFXComponent::OnBurnChanged(const FRPGBurnPresentationState&) { Refresh(); }

void URPGCombatStatusVFXComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!BoundASC.IsValid() || BoundASC->GetAvatarActor() != GetOwner())
		if (auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner()))
			InitializeWithAbilitySystem(*ASC);
	Refresh();
}

void URPGCombatStatusVFXComponent::Refresh()
{
	if (!HasBegunPlay() || bEnding || bRefreshing || GetNetMode() == NM_DedicatedServer || !GetWorld()) return;
	TGuardValue<bool> Guard(bRefreshing, true);
	auto* Character = Cast<ARPGBaseCharacter>(GetOwner());
	auto* C = Control.Get();
	auto* ASC = BoundASC.Get();
	const auto* Clock = GetWorld()->GetGameState();
	if (!IsValid(Character) || !C || !ASC || ASC->GetAvatarActor() != Character ||
		(GetNetMode() == NM_Client && !Clock) || !bAssetsReady)
	{
		ClearEffects();
		SetComponentTickEnabled(IsValid(Character) && C != nullptr);
		return;
	}

	const double LocalTime = GetWorld()->GetTimeSeconds();
	const double Now = Clock ? Clock->GetServerWorldTimeSeconds() : LocalTime;
	const uint32 Recovery = Character->GetCombatPresentationRevision();
	if (bHaveRecovery && PresentationRecovery != Recovery) ResetPresentation();
	PresentationRecovery = Recovery;
	bHaveRecovery = true;

	const auto* Attributes = ASC->GetSet<URPGAttributeSet>();
	if (Character->IsActorBeingDestroyed() || !Attributes || !FMath::IsFinite(Attributes->GetCurrentHealth())
		|| Attributes->GetCurrentHealth() <= 0.f || ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)
		|| IsDungeonGameplayRevoked(Character))
	{
		ClearEffects();
		bHaveStatObservation = false;
		SetComponentTickEnabled(false);
		return;
	}
	for (int32 I = TransientEffects.Num()-1; I >= 0; --I)
	{
		auto& Entry = TransientEffects[I];
		if (!Entry.Component.IsValid() || LocalTime >= Entry.DestroyAt)
		{
			if (auto* Effect = Entry.Component.Get()) Effect->DestroyComponent();
			TransientEffects.RemoveAtSwap(I);
		}
	}

	const auto Slow = C->GetSlowPresentationState();
	const auto Burn = C->GetBurnPresentationState();
	const bool bSlow = RPGStatusVFX::IsCurrent(Slow.bActive, Slow.RecoveryRevision, Recovery, Slow.EndServerTime, Now);
	const bool bBurn = RPGStatusVFX::IsCurrent(Burn.Stacks > 0, Burn.RecoveryRevision, Recovery, Burn.EndServerTime, Now);
	// Stat tags are replicated even by the Minimal NPC ASC. They are read-only and
	// represent the active stack group; do not spawn one component per GE handle.
	const bool bDefense = ASC->HasMatchingGameplayTag(RPGDefenseReduction::StatusTag());
	const bool bVulnerability = ASC->HasMatchingGameplayTag(RPGDamageTakenIncrease::StatusTag());
	SetSlow(bSlow);
	SetBurn(bBurn);
	SetMarker(DefenseMarker, bDefense, FLinearColor(.54f, .13f, .95f), 1.f, 1.20f);
	SetMarker(VulnerabilityMarker, bVulnerability, FLinearColor(1.f, .09f, .16f), 2.f, 1.48f);

	const float Size = RadiusScale(*Character);
	const FRotator Facing(0., Character->GetActorRotation().Yaw, 0.);
	if (bHaveStatObservation && bDefense && !bDefenseObserved)
		PlayImpact(DefenseBreak.Get(), Character->GetActorLocation(), Facing, Size * .65f);
	if (bHaveStatObservation && bVulnerability && !bVulnerabilityObserved)
		PlayImpact(VulnerabilityImpact.Get(), Character->GetActorLocation(), Facing, Size * .4f);
	bHaveStatObservation = true;
	bDefenseObserved = bDefense;
	bVulnerabilityObserved = bVulnerability;

	SetComponentTickEnabled(bSlow || bBurn || bDefense || bVulnerability || !TransientEffects.IsEmpty());
}

void URPGCombatStatusVFXComponent::SetMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bShow,
	FLinearColor Color, float Pattern, float RadiusMultiplier)
{
	if (!bShow) { DestroyVisual(Marker); return; }
	if (IsValid(Marker.Get()) || !MarkerMesh.Get() || !MarkerMaterial.Get()) return;
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetRootComponent()) return;
	const auto* Capsule = Character->GetCapsuleComponent();
	const float Radius = FMath::Clamp(Capsule->GetScaledCapsuleRadius() * RadiusMultiplier, 24.f, 180.f);
	Marker = NewObject<UStaticMeshComponent>(Character, NAME_None, RF_Transient);
	Marker->SetMobility(EComponentMobility::Movable);
	Marker->SetupAttachment(Character->GetRootComponent());
	Marker->SetAbsolute(false, false, true);
	Marker->SetRelativeScale3D(FVector(Radius * 2.f / 100.f, Radius * 2.f / 100.f, 1.f));
	const FVector Offset(0., 0., -Capsule->GetScaledCapsuleHalfHeight() + 4.f + Pattern);
	Marker->SetRelativeLocation(Character->GetActorTransform().InverseTransformVector(Offset));
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetGenerateOverlapEvents(false);
	Marker->SetCanEverAffectNavigation(false);
	Marker->SetCastShadow(false);
	Marker->bReceivesDecals = false;
	Marker->SetStaticMesh(MarkerMesh.Get());
	Marker->SetMaterial(0, MarkerMaterial.Get());
	Marker->RegisterComponent();
	if (auto* Mat = Marker->CreateDynamicMaterialInstance(0))
	{
		Mat->SetVectorParameterValue(TEXT("StatusTint"), Color);
		Mat->SetScalarParameterValue(TEXT("Pattern"), Pattern);
	}
}

void URPGCombatStatusVFXComponent::SetSlow(bool bShow)
{
	if (!bShow) { DestroyVisual(ColdInstance); DestroyVisual(SlowMarker); return; }
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character) return;
	// The low-profile cyan marker is always available. The optional imported cold
	// aura adds a restrained secondary layer without becoming a build dependency.
	SetMarker(SlowMarker, true, FLinearColor(.08f, .62f, 1.f), 0.f, .94f);
	if (!IsValid(ColdInstance.Get()) && OptionalColdAura.Get())
	{
		const FVector Relative = Character->GetActorTransform().InverseTransformPosition(Feet(*Character));
		ColdInstance = UGameplayStatics::SpawnEmitterAttached(OptionalColdAura.Get(), Character->GetRootComponent(),
			NAME_None, Relative, FRotator::ZeroRotator, FVector(RadiusScale(*Character) * .28f),
			EAttachLocation::KeepRelativeOffset, false, EPSCPoolMethod::None, true);
	}
}

void URPGCombatStatusVFXComponent::SetBurn(bool bShow)
{
	if (!bShow) { DestroyVisual(BurnInstance); return; }
	if (IsValid(BurnInstance.Get()) || !BurnBody.Get()) return;
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetMesh()) return;
	BurnInstance = UNiagaraFunctionLibrary::SpawnSystemAttached(BurnBody.Get(), Character->GetMesh(),
		NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, FVector::OneVector,
		EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, true, false);
}

void URPGCombatStatusVFXComponent::TrackImpact(UFXSystemComponent* Effect)
{
	if (IsValid(Effect)) TransientEffects.Add({Effect, GetWorld()->GetTimeSeconds() + 1.5});
}

void URPGCombatStatusVFXComponent::PlayImpact(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, float Scale)
{
	if (!System) return;
	TrackImpact(UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, Location, Rotation,
		FVector(Scale), true, true, ENCPoolMethod::None, true));
}
