#include "Component/Combat/RPGCombatStatusVFXComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGBaseCharacter.h"
#include "Character/RPGPlayer.h"
#include "Components/MaterialBillboardComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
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
#include "GameFramework/PlayerController.h"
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
	FGameplayTag BowReadyTag()
	{
		static const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.Identity.Bow.Aiming.Ready"));
		return Tag;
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
	BurnBody = Asset<UNiagaraSystem>(TEXT("/Game/Effects/Niagara/Rage/NS_SampleSKFire.NS_SampleSKFire"));
	CleanseVisual = Asset<UNiagaraSystem>(TEXT("/Game/Effects/Packs/RPGEffects/ParticlesNiagara/Priest/HealBurst/NS_Priest_Heal_Burst.NS_Priest_Heal_Burst"));
	CleanseMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_CleanseBurst.M_CleanseBurst"));
	BodyMesh = Asset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	BodyMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_StatDebuffBody.M_StatDebuffBody"));
	FocusMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/SkillSignals/M_LanceGlint.M_LanceGlint"));
	MarkerMesh = Asset<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
	MarkerMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_StatusDebuffMark.M_StatusDebuffMark"));
	AdditionalMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_AdditionalDebuff.M_AdditionalDebuff"));
	PoisonCloudMaterial = Asset<UMaterialInterface>(TEXT("/Game/Effects/CombatStatusVFX/M_PoisonCloud.M_PoisonCloud"));
	OptionalColdAura = Asset<UParticleSystem>(TEXT("/Game/Effects/Packs/InfinityBladeEffects/Effects/FX_Skill_Aura/P_AuraCircle_Ice_Base_01.P_AuraCircle_Ice_Base_01"));
	OptionalBleedBurst = Asset<UParticleSystem>(TEXT("/Game/Effects/Packs/ParagonGrux/FX/Particles/Abilities/Primary/FX/P_Grux_ApplyBleed.P_Grux_ApplyBleed"));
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
	TArray<FSoftObjectPath> CleansePaths;
	for (const auto& Path : { CleanseVisual.ToSoftObjectPath(), CleanseMaterial.ToSoftObjectPath(), MarkerMesh.ToSoftObjectPath() })
		if (Path.IsValid()) CleansePaths.AddUnique(Path);
	if (!CleansePaths.IsEmpty())
		CleanseAssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(CleansePaths,
			FStreamableDelegate::CreateUObject(this, &ThisClass::Refresh));
	TArray<FSoftObjectPath> Paths;
	auto Add = [&Paths](const auto& Ref) { if (!Ref.IsNull()) Paths.AddUnique(Ref.ToSoftObjectPath()); };
	Add(MarkerMesh); Add(PoisonCloudMaterial);
	if (!Paths.IsEmpty())
		PoisonAssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
			FStreamableDelegate::CreateUObject(this, &ThisClass::Refresh));
	Paths.Reset();
	if (GetOwner()->IsA<ARPGPlayer>() && FApp::CanEverRender()) Add(FocusMaterial);
	Add(BurnBody); Add(BodyMesh); Add(BodyMaterial); Add(MarkerMesh); Add(MarkerMaterial); Add(AdditionalMaterial);
	if (FPackageName::DoesPackageExist(OptionalColdAura.ToSoftObjectPath().GetLongPackageName())) Add(OptionalColdAura);
	AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnAssetsLoaded));
	if (!AssetLoad.IsValid()) OnAssetsLoaded();
	// The optional Fab particle packs must not delay the shipped markers.
	Paths.Reset();
	if (FPackageName::DoesPackageExist(OptionalBleedBurst.ToSoftObjectPath().GetLongPackageName())) Add(OptionalBleedBurst);
	if (!Paths.IsEmpty())
		AdditionalAssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
			FStreamableDelegate::CreateUObject(this, &ThisClass::Refresh));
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
		for (auto Kind : RPGAdditionalDebuff::Kinds)
			AdditionalTagHandles.Add(ASC.RegisterGameplayTagEvent(RPGAdditionalDebuff::StatusTag(Kind)).AddUObject(this, &ThisClass::OnTagChanged));
		if (GetOwner()->IsA<ARPGPlayer>() && FApp::CanEverRender())
			FocusTagHandle = ASC.RegisterGameplayTagEvent(BowReadyTag()).AddUObject(this, &ThisClass::OnTagChanged);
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
		for (int32 Index = 0; Index < AdditionalTagHandles.Num(); ++Index)
			ASC->RegisterGameplayTagEvent(RPGAdditionalDebuff::StatusTag(RPGAdditionalDebuff::Kinds[Index])).Remove(AdditionalTagHandles[Index]);
		if (FocusTagHandle.IsValid())
			ASC->RegisterGameplayTagEvent(BowReadyTag()).Remove(FocusTagHandle);
		ASC->RegisterGameplayTagEvent(RPGGameplayTags::Shared_Status_Death).Remove(DeathTagHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).Remove(HealthHandle);
	}
	FocusTagHandle.Reset();
	AdditionalTagHandles.Reset();
	BoundASC.Reset();
}

void URPGCombatStatusVFXComponent::ResetPresentation()
{
	ClearEffects();
	bHaveRecovery = false;
	bHaveStatObservation = false;
}

void URPGCombatStatusVFXComponent::ClearEffects()
{
	DestroyVisual(FocusLight);
	DestroyVisual(BurnInstance);
	DestroyVisual(CleanseInstance);
	DestroyVisual(CleanseGround);
	DestroyVisual(CleanseSparks);
	PendingCleanseTime = -1.;
	CleanseStopTime = 0.;
	DestroyVisual(ColdInstance);
	DestroyVisual(SlowMarker);
	DestroyVisual(DefenseMarker);
	DestroyVisual(VulnerabilityMarker);
	for (auto& Marker : AdditionalMarkers) DestroyVisual(Marker);
	AdditionalMarkers.Reset();
	DestroyVisual(RootGround);
	SetPoison(false);
	DestroyVisual(BleedBurst);
	DestroyVisual(BleedSpray);
	BleedSprayTime = -1.;
	bObservedBleed = false;
}

void URPGCombatStatusVFXComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnding = true;
	if (AssetLoad) { AssetLoad->CancelHandle(); AssetLoad.Reset(); }
	if (PoisonAssetLoad) { PoisonAssetLoad->CancelHandle(); PoisonAssetLoad.Reset(); }
	if (CleanseAssetLoad) { CleanseAssetLoad->CancelHandle(); CleanseAssetLoad.Reset(); }
	if (AdditionalAssetLoad) { AdditionalAssetLoad->CancelHandle(); AdditionalAssetLoad.Reset(); }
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
		(GetNetMode() == NM_Client && !Clock))
	{
		ClearEffects();
		bHaveStatObservation = false;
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

	SetPoison(ASC->HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Poison)));
	const bool bCleanse = UpdateCleanse(Now, LocalTime, Recovery);
	if (!bAssetsReady)
	{
		SetComponentTickEnabled(true);
		return;
	}

	const auto Slow = C->GetSlowPresentationState();
	const auto Burn = C->GetBurnPresentationState();
	const bool bSlow = RPGStatusVFX::IsCurrent(Slow.bActive, Slow.RecoveryRevision, Recovery, Slow.EndServerTime, Now);
	const bool bBurn = RPGStatusVFX::IsCurrent(Burn.Stacks > 0, Burn.RecoveryRevision, Recovery, Burn.EndServerTime, Now);
	// Stat tags are replicated even by the Minimal NPC ASC. They are read-only and
	// represent the active stack group; do not spawn one component per GE handle.
	const bool bDefense = ASC->HasMatchingGameplayTag(RPGDefenseReduction::StatusTag());
	const bool bVulnerability = ASC->HasMatchingGameplayTag(RPGDamageTakenIncrease::StatusTag());
	if (FocusTagHandle.IsValid()) SetFocusReady(ASC->HasMatchingGameplayTag(BowReadyTag()));
	SetSlow(bSlow);
	SetBurn(bBurn);
	SetBodyMarker(DefenseMarker, bDefense, EBodyMark::FracturedShield);
	SetBodyMarker(VulnerabilityMarker, bVulnerability, EBodyMark::Vulnerability);
	bHaveStatObservation = true;

	const bool bAdditional = RefreshAdditionalMarks(*ASC, *C);
	SetComponentTickEnabled(bSlow || bBurn || bDefense || bVulnerability || bAdditional || bCleanse);
}

void URPGCombatStatusVFXComponent::SetFocusReady(bool bShow)
{
	if (!bShow)
	{
		DestroyVisual(FocusLight);
		return;
	}
	// Only the replicated ready state lights the grip. Consumption and cancellation
	// remove the same tag, so there is no second client-side charge timer.
	if (FocusLight || !FocusMaterial.IsValid()) return;
	auto* Character = Cast<ACharacter>(GetOwner());
	auto* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !Mesh->DoesSocketExist(TEXT("hand_l"))) return;
	FocusLight = NewObject<UMaterialBillboardComponent>(Character, NAME_None, RF_Transient);
	FocusLight->SetupAttachment(Mesh, TEXT("hand_l"));
	FocusLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FocusLight->SetCanEverAffectNavigation(false);
	FocusLight->SetGenerateOverlapEvents(false);
	FocusLight->SetCastShadow(false);
	auto* Light = UMaterialInstanceDynamic::Create(FocusMaterial.Get(), FocusLight);
	Light->SetVectorParameterValue(TEXT("GlintColor"), FLinearColor(.63f, 3.1f, 4.3f));
	FocusLight->AddElement(Light, nullptr, false, 28.f, 23.f, nullptr);
	FocusLight->RegisterComponent();
}

void URPGCombatStatusVFXComponent::PlayCleanseBurst(uint32 Recovery, double ServerTimestamp)
{
	if (bEnding || !HasBegunPlay() || GetNetMode() == NM_DedicatedServer
		|| !FMath::IsFinite(ServerTimestamp) || ServerTimestamp < 0.) return;
	const auto* Character = Cast<ARPGBaseCharacter>(GetOwner());
	if (!Character || Character->GetCombatPresentationRevision() != Recovery) return;
	Refresh();
	PendingCleanseTime = ServerTimestamp;
	PendingCleanseRecovery = Recovery;
	SetComponentTickEnabled(true);
	Refresh();
}

bool URPGCombatStatusVFXComponent::UpdateCleanse(double ServerNow, double LocalNow, uint32 Recovery)
{
	if (CleanseInstance && (!IsValid(CleanseInstance.Get()) || LocalNow >= CleanseStopTime))
		DestroyVisual(CleanseInstance);
	if (LocalNow >= CleanseStopTime - .65)
	{
		DestroyVisual(CleanseGround);
		DestroyVisual(CleanseSparks);
	}
	if (PendingCleanseTime >= 0.)
	{
		// A delayed packet or asset load must never replay an old cleanse.
		if (PendingCleanseRecovery != Recovery || !FMath::IsFinite(ServerNow) || ServerNow - PendingCleanseTime > 1.)
			PendingCleanseTime = -1.;
		else if ((CleanseMaterial.Get() && MarkerMesh.Get()) ||
			(CleanseVisual.Get() && (!CleanseAssetLoad || CleanseAssetLoad->HasLoadCompleted())))
		{
			auto* Character = Cast<ACharacter>(GetOwner());
			PendingCleanseTime = -1.;
			if (Character && Character->GetRootComponent())
			{
				DestroyVisual(CleanseInstance);
				DestroyVisual(CleanseGround);
				DestroyVisual(CleanseSparks);
				const FVector Relative = Character->GetActorTransform().InverseTransformPosition(Feet(*Character));
				if (CleanseVisual.Get())
					CleanseInstance = UNiagaraFunctionLibrary::SpawnSystemAttached(CleanseVisual.Get(), Character->GetRootComponent(),
						NAME_None, Relative, FRotator::ZeroRotator, FVector(RadiusScale(*Character) * .78f),
						EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None, true, false);
				CleanseStopTime = LocalNow + 1.8;
				// Explicit one-shot flash supplements the healing pack's particles. Never
				// leave a persistent ground circle or conceal the character's silhouette.
				if (MarkerMesh.Get() && CleanseMaterial.Get())
				{
					const auto* Capsule = Character->GetCapsuleComponent();
					const float R = Capsule->GetScaledCapsuleRadius();
					const float H = Capsule->GetScaledCapsuleHalfHeight();
					CleanseGround = CreateMarker(*MarkerMesh.Get(), *CleanseMaterial.Get(),
						FVector(R * 6.8f, R * 6.8f, 100.f) / 100.f, -H + 6.f, true);
					CleanseSparks = CreateMarker(*MarkerMesh.Get(), *CleanseMaterial.Get(),
						FVector(R * 5.2f, H * 2.9f, 100.f) / 100.f, H * .13f, true);
					auto SetPulse = [LocalNow](UStaticMeshComponent* Component, float Layer)
					{
						if (Component)
							if (auto* Mat = Component->CreateDynamicMaterialInstance(0))
							{
								Mat->SetScalarParameterValue(TEXT("Layer"), Layer);
								Mat->SetScalarParameterValue(TEXT("PulseTime"), float(LocalNow));
							}
					};
					SetPulse(CleanseGround, 0.f);
					SetPulse(CleanseSparks, 1.f);
				}
			}
		}
	}
	if (IsValid(CleanseSparks.Get()))
		if (auto* PC = GetWorld()->GetFirstPlayerController())
		{
			FVector Eye; FRotator ViewRotation;
			PC->GetPlayerViewPoint(Eye, ViewRotation);
			const FVector Normal = (Eye - CleanseSparks->GetComponentLocation()).GetSafeNormal();
			if (!Normal.IsNearlyZero()) CleanseSparks->SetWorldRotation(FRotationMatrix::MakeFromZY(Normal, FVector::UpVector).Rotator());
		}
	return PendingCleanseTime >= 0. || IsValid(CleanseInstance.Get()) || IsValid(CleanseGround.Get()) || IsValid(CleanseSparks.Get());
}

void URPGCombatStatusVFXComponent::SetAdditionalMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bShow, int32 Pattern)
{
	if (!bShow) { DestroyVisual(Marker); return; }
	if (IsValid(Marker.Get()) || !AdditionalMaterial.Get()) return;
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character) return;
	const auto* Capsule = Character->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Half = Capsule->GetScaledCapsuleHalfHeight();
	// Poison surrounds the body, blood starts at the torso, silence is above the
	// head, and root uses an ankle band plus ground anchors.
	const float Radii[] = {1.60f, .94f, .76f, 1.10f, 1.72f};
	const float Heights[] = {1.60f, 1.02f, 1.f, .19f, 1.f};
	const float Centers[] = {.08f, .18f, 1.27f, -.81f, -1.f};
	const bool bPlane = Pattern == 2 || Pattern == 4;
	auto* Mesh = bPlane ? MarkerMesh.Get() : BodyMesh.Get();
	if (!Mesh) return;
	const float Diameter = 2.f * Radius * Radii[Pattern];
	Marker = CreateMarker(*Mesh, *AdditionalMaterial.Get(), FVector(Diameter, Diameter, bPlane ? 100.f : Half * Heights[Pattern]) / 100.f,
		Half * Centers[Pattern] + (Pattern == 4 ? 5.f : 0.f), true);
	if (Marker)
		if (auto* Mat = Marker->CreateDynamicMaterialInstance(0))
		{
			Mat->SetScalarParameterValue(TEXT("Pattern"), float(Pattern));
			Mat->SetScalarParameterValue(TEXT("PulseTime"), -10.f);
		}
}

bool URPGCombatStatusVFXComponent::RefreshAdditionalMarks(UAbilitySystemComponent& ASC, URPGCombatControlComponent& CombatControl)
{
	const int32 Count = UE_ARRAY_COUNT(RPGAdditionalDebuff::Kinds);
	AdditionalMarkers.SetNum(Count);
	bool Active[Count] = {};
	bool bAny = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Active[Index] = ASC.HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(RPGAdditionalDebuff::Kinds[Index]));
		if (Index >= 2) SetAdditionalMarker(AdditionalMarkers[Index], Active[Index], Index);
		bAny |= Active[Index];
	}
	SetAdditionalMarker(RootGround, Active[3], 4);
	if (auto* Seal = AdditionalMarkers[2].Get())
		if (auto* PC = GetWorld()->GetFirstPlayerController())
		{
			FVector Eye; FRotator ViewRotation;
			PC->GetPlayerViewPoint(Eye, ViewRotation);
			const FVector Normal = (Eye - Seal->GetComponentLocation()).GetSafeNormal();
			if (!Normal.IsNearlyZero()) Seal->SetWorldRotation(FRotationMatrix::MakeFromZY(Normal, FVector::UpVector).Rotator());
		}
	auto* Character = CastChecked<ACharacter>(GetOwner());
	const uint32 Pulse = CombatControl.GetBleedPulse();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Active[1])
	{
		DestroyVisual(BleedBurst);
		DestroyVisual(BleedSpray);
		BleedSprayTime = -1.;
		bObservedBleed = false;
	}
	else
	{
		if (bObservedBleed && LastBleedPulse != Pulse)
		{
			BleedSprayTime = Now;
			SetAdditionalMarker(BleedSpray, true, 1);
			if (BleedSpray)
				if (auto* Mat = Cast<UMaterialInstanceDynamic>(BleedSpray->GetMaterial(0)))
					Mat->SetScalarParameterValue(TEXT("PulseTime"), float(Now));
			DestroyVisual(BleedBurst);
			if (OptionalBleedBurst.Get())
				BleedBurst = UGameplayStatics::SpawnEmitterAttached(OptionalBleedBurst.Get(), Character->GetRootComponent(),
					NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, FVector(RadiusScale(*Character) * .65f),
					EAttachLocation::KeepRelativeOffset, true, EPSCPoolMethod::None, true);
		}
		if (BleedSprayTime >= 0.)
		{
			const float Age = float(Now - BleedSprayTime);
			if (Age >= .48f)
			{
				DestroyVisual(BleedSpray);
				DestroyVisual(BleedBurst);
				BleedSprayTime = -1.;
			}
			else if (BleedSpray)
			{
				const auto* Capsule = Character->GetCapsuleComponent();
				const float Travel = FMath::Clamp(Age / .48f, 0.f, 1.f);
				const float Diameter = 2.f * Capsule->GetScaledCapsuleRadius()
					* FMath::Lerp(.94f, 1.85f, 1.f - FMath::Square(1.f - Travel));
				BleedSpray->SetRelativeScale3D(FVector(Diameter, Diameter, Capsule->GetScaledCapsuleHalfHeight() * 1.02f) / 100.f);
			}
		}
		bObservedBleed = true;
	}
	LastBleedPulse = Pulse;
	return bAny;
}

void URPGCombatStatusVFXComponent::SetPoison(bool bShow)
{
	if (!bShow)
	{
		for (auto& Cloud : PoisonClouds) DestroyVisual(Cloud);
		PoisonClouds.Reset();
		return;
	}
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !MarkerMesh.Get() || !PoisonCloudMaterial.Get()) return;
	const auto* Capsule = Character->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Half = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Center = Character->GetActorLocation();
	FVector Eye = Center + FVector(350., -450., 350.);
	if (auto* PC = GetWorld()->GetFirstPlayerController())
	{
		FRotator ViewRotation;
		PC->GetPlayerViewPoint(Eye, ViewRotation);
	}
	// A staggered group of soft, independently rising puffs. The camera-facing
	// surfaces avoid rigid columns and leave gaps where the armor is readable.
	constexpr int32 PuffCount = 6;
	PoisonClouds.SetNum(PuffCount);
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 I = 0; I < PuffCount; ++I)
	{
		auto& Cloud = PoisonClouds[I];
		if (!IsValid(Cloud.Get()))
		{
			Cloud = CreateMarker(*MarkerMesh.Get(), *PoisonCloudMaterial.Get(), FVector::OneVector, 0.f, true);
			if (Cloud)
				if (auto* Mat = Cloud->CreateDynamicMaterialInstance(0))
					Mat->SetScalarParameterValue(TEXT("Seed"), float(I+1));
		}
		if (!Cloud) continue;
		const float Duration = 1.7f + .17f * (I % 3);
		const float Life = FMath::Frac(Now / Duration + float(I) / PuffCount);
		const float Phase = I * 2.399963f + Now * .48f + Life * .55f;
		const float Distance = Radius * FMath::Lerp(.76f, 1.36f, Life);
		const FVector Location = Center + FVector(FMath::Cos(Phase)*Distance, FMath::Sin(Phase)*Distance,
			Half * (-.46f + 1.10f*Life + .11f*float(I%2)));
		const FVector Normal = (Eye-Location).GetSafeNormal();
		Cloud->SetWorldLocation(Location);
		if (!Normal.IsNearlyZero()) Cloud->SetWorldRotation(FRotationMatrix::MakeFromZY(Normal, FVector::UpVector).Rotator());
		const float Size = Radius * FMath::Lerp(1.60f, 2.18f, Life) / 100.f;
		Cloud->SetWorldScale3D(FVector(Size, Size, 1.f));
		if (auto* Mat = Cast<UMaterialInstanceDynamic>(Cloud->GetMaterial(0)))
			Mat->SetScalarParameterValue(TEXT("Life"), Life);
	}
}

UStaticMeshComponent* URPGCombatStatusVFXComponent::CreateMarker(UStaticMesh& Mesh, UMaterialInterface& Material,
	FVector Scale, float HeightOffset, bool bAbsoluteRotation)
{
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetRootComponent()) return nullptr;
	auto* Marker = NewObject<UStaticMeshComponent>(Character, NAME_None, RF_Transient);
	Marker->SetMobility(EComponentMobility::Movable);
	Marker->SetupAttachment(Character->GetRootComponent());
	Marker->SetAbsolute(false, bAbsoluteRotation, true);
	Marker->SetRelativeScale3D(Scale);
	const FVector Offset(0., 0., HeightOffset);
	Marker->SetRelativeLocation(Character->GetActorTransform().InverseTransformVector(Offset));
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetGenerateOverlapEvents(false);
	Marker->SetCanEverAffectNavigation(false);
	Marker->SetCastShadow(false);
	Marker->bReceivesDecals = false;
	Marker->SetStaticMesh(&Mesh);
	Marker->SetMaterial(0, &Material);
	Marker->RegisterComponent();
	return Marker;
}

void URPGCombatStatusVFXComponent::SetBodyMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bActive, EBodyMark Kind)
{
	if (!bActive) { DestroyVisual(Marker); return; }
	if (IsValid(Marker.Get()) || !BodyMesh.Get() || !BodyMaterial.Get()) return;
	const auto* Capsule = CastChecked<ACharacter>(GetOwner())->GetCapsuleComponent();
	const bool bCurse = Kind == EBodyMark::Vulnerability;
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius() * (bCurse ? 1.20f : 1.60f);
	const float Height = HalfHeight * (bCurse ? 0.82f : 0.92f);
	// The engine cylinder has a 100 cm diameter and height. The two marks occupy
	// separate bands so the broken shields and the curse can be read together.
	Marker = CreateMarker(*BodyMesh.Get(), *BodyMaterial.Get(), FVector(2.f*Radius, 2.f*Radius, Height) / 100.f,
		HalfHeight * (bCurse ? 0.63f : 0.16f), true);
	if (!Marker) return;
	if (auto* Mat = Marker->CreateDynamicMaterialInstance(0))
	{
		Mat->SetScalarParameterValue(TEXT("Vulnerability"), bCurse ? 1.f : 0.f);
		// An initial replicated snapshot starts in the sustained pose.
		Mat->SetScalarParameterValue(TEXT("AppliedTime"), GetWorld()->GetTimeSeconds() - (bHaveStatObservation ? 0.f : 1.f));
	}
}

void URPGCombatStatusVFXComponent::SetSlow(bool bShow)
{
	if (!bShow) { DestroyVisual(ColdInstance); DestroyVisual(SlowMarker); return; }
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character) return;
	// The low-profile cyan marker is always available. The optional imported cold
	// aura adds a restrained secondary layer without becoming a build dependency.
	if (!IsValid(SlowMarker.Get()) && MarkerMesh.Get() && MarkerMaterial.Get())
	{
		const auto* Capsule = Character->GetCapsuleComponent();
		const float Radius = FMath::Clamp(Capsule->GetScaledCapsuleRadius() * .94f, 24.f, 180.f);
		SlowMarker = CreateMarker(*MarkerMesh.Get(), *MarkerMaterial.Get(), FVector(Radius / 50.f, Radius / 50.f, 1.f),
			-Capsule->GetScaledCapsuleHalfHeight() + 4.f, false);
		if (SlowMarker)
		{
			if (auto* Mat = SlowMarker->CreateDynamicMaterialInstance(0))
			{
				Mat->SetVectorParameterValue(TEXT("StatusTint"), FLinearColor(.08f, .62f, 1.f));
				Mat->SetScalarParameterValue(TEXT("Pattern"), 0.f);
			}
		}
	}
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
