#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Combat/RPGCombatStatusVFXComponent.h"
#include "Component/Combat/RPGShieldComponent.h"
#include "Combat/RPGSupportBuff.h"
#include "Riding/RPGRidingDamageScope.h"
#include "Skill/RPGClassSkillPolicy.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGBaseCharacter.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayEffect/RPGStunEffect.h"
#include "GameplayEffect/RPGSlowEffect.h"
#include "GameplayEffect/RPGBurnEffect.h"
#include "GameplayEffect/RPGDefenseReductionEffect.h"
#include "GameplayEffect/RPGDamageTakenIncreaseEffect.h"
#include "AIController.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/ConstructorHelpers.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Component/Combat/RPGCombatContributionComponent.h"

URPGCombatControlComponent::URPGCombatControlComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = .05f;
	// Cook the two death-only assets without adding collision to living Gruntlings.
	static ConstructorHelpers::FObjectFinder<UPhysicsAsset> Guardian(TEXT("/Game/Characters/NPC/Gruntling/PA_Gruntling_Guardian.PA_Gruntling_Guardian"));
	static ConstructorHelpers::FObjectFinder<UPhysicsAsset> Glacer(TEXT("/Game/Characters/NPC/Gruntling/PA_Gruntling_Glacer.PA_Gruntling_Glacer"));
	GuardianDeathPhysics = Guardian.Object;
	GlacerDeathPhysics = Glacer.Object;
	StunVisual = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Effects/Packs/RPGEffects/ParticlesNiagara/StatusEffects/Stun/NS_Status_Stun.NS_Status_Stun")));
}

void URPGCombatControlComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, StunState);
	DOREPLIFETIME(ThisClass, StaggerState);
	DOREPLIFETIME(ThisClass, KnockbackState);
	DOREPLIFETIME(ThisClass, AirborneState);
	DOREPLIFETIME(ThisClass, AirborneDeath);
	DOREPLIFETIME(ThisClass, SlowState);
	DOREPLIFETIME(ThisClass, BurnState);
	DOREPLIFETIME(ThisClass, BleedPulse);
}

void URPGCombatControlComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer && !StunVisual.IsNull())
	{
		StunVisualLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(StunVisual.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(this, &ThisClass::UpdateVisual));
	}
	if (auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner())) InitializeWithAbilitySystem(*ASC);
	if (AirborneDeath.ExecutionId) OnRep_AirborneDeath();
}

bool URPGCombatControlComponent::IsLivingAvatar(const AActor* Actor) const
{
	const auto* ASC = IsValid(Actor) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Actor)) : nullptr;
	const auto* Attributes = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	return IsValid(Actor) && !Actor->IsActorBeingDestroyed() && ASC && ASC->GetAvatarActor() == Actor && Attributes
		&& FMath::IsFinite(Attributes->GetCurrentHealth()) && Attributes->GetCurrentHealth() > 0.f
		&& !ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death) && !IsDungeonGameplayRevoked(Actor);
}

uint32 URPGCombatControlComponent::RecoveryRevision() const
{
	const auto* Character = Cast<ARPGBaseCharacter>(GetOwner());
	return Character ? Character->GetCombatPresentationRevision() : 0;
}

void URPGCombatControlComponent::Unbind()
{
	if (!BoundASC.IsValid()) return;
	BoundASC->RegisterGameplayTagEvent(RPGCombatControl::StunTag()).Remove(StunTagHandle);
	BoundASC->RegisterGameplayTagEvent(RPGStagger::StatusTag()).Remove(StaggerTagHandle);
	BoundASC->RegisterGameplayTagEvent(RPGSlow::StatusTag()).Remove(SlowTagHandle);
	BoundASC->RegisterGameplayTagEvent(RPGKnockback::StatusTag()).Remove(KnockbackTagHandle);
	BoundASC->RegisterGameplayTagEvent(RPGAirborne::SequenceTag()).Remove(AirborneTagHandle);
	BoundASC->RegisterGameplayTagEvent(RPGGameplayTags::Shared_Status_Death).Remove(DeathTagHandle);
	BoundASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).Remove(HealthHandle);
	for (const auto& Handle : OwnedStuns)
	{
		if (auto* Delegate = BoundASC->OnGameplayEffectRemoved_InfoDelegate(Handle)) Delegate->RemoveAll(this);
		if (auto* Delegate = BoundASC->OnGameplayEffectInhibitionChangedDelegate(Handle)) Delegate->RemoveAll(this);
	}
}

void URPGCombatControlComponent::InitializeWithAbilitySystem(UAbilitySystemComponent& ASC)
{
	if (bEnding || ASC.GetAvatarActor() != GetOwner()
		|| UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner()) != &ASC) return;
	if (BoundASC.Get() != &ASC)
	{
		if (BoundASC.IsValid()) ResetAirborneDeath();
		++LifetimeEpoch;
		IRPGClassSkillPolicy::NotifyCombatContextChanged(GetOwner(), ERPGClassCombatChange::Revoked);
		if (auto* Shield = GetOwner()->FindComponentByClass<URPGShieldComponent>()) Shield->ClearShields();
		if (auto* Meter = GetOwner()->FindComponentByClass<URPGCombatContributionComponent>()) Meter->ResetForAvatarReuse();
		Unbind();
		EndKnockback(ERPGKnockbackEndReason::LifeChanged);
		EndAirborne(ERPGAirborneEndReason::LifeChanged);
		ClearOwnedStuns();
		ClearOwnedStaggers();
		ClearOwnedSlows();
		ClearOwnedBurns();
		ClearOwnedAdditionalDebuffs();
		ClearOwnedDefenseReductions();
		ClearOwnedDamageTakenIncreases();
		RPGSupportBuff::Remove(BoundASC.Get());
		ClearAbilityImmunities();
		BoundASC = &ASC;
		BoundRecoveryRevision = RecoveryRevision();
		StunTagHandle = ASC.RegisterGameplayTagEvent(RPGCombatControl::StunTag()).AddUObject(this, &ThisClass::HandleTagChanged);
		StaggerTagHandle = ASC.RegisterGameplayTagEvent(RPGStagger::StatusTag()).AddUObject(this, &ThisClass::HandleTagChanged);
		SlowTagHandle = ASC.RegisterGameplayTagEvent(RPGSlow::StatusTag()).AddUObject(this, &ThisClass::HandleTagChanged);
		KnockbackTagHandle = ASC.RegisterGameplayTagEvent(RPGKnockback::StatusTag()).AddUObject(this, &ThisClass::HandleTagChanged);
		AirborneTagHandle = ASC.RegisterGameplayTagEvent(RPGAirborne::SequenceTag()).AddUObject(this, &ThisClass::HandleTagChanged);
		DeathTagHandle = ASC.RegisterGameplayTagEvent(RPGGameplayTags::Shared_Status_Death).AddUObject(this, &ThisClass::HandleTagChanged);
		HealthHandle = ASC.GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
	}
	RefreshControl();
	if (auto* VFX = GetOwner()->FindComponentByClass<URPGCombatStatusVFXComponent>()) VFX->InitializeWithAbilitySystem(ASC);
}

bool URPGCombatControlComponent::HasUncancellableCombatAbility() const
{
	if (!BoundASC.IsValid()) return false;
	for (const auto& Spec : BoundASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive() || !RPGCombatControl::IsStunAffectedAbility(Spec.Ability)) continue;
		for (const UGameplayAbility* Instance : Spec.GetAbilityInstances())
			if (Instance && Instance->IsActive() && !Instance->CanBeCanceled()) return true;
	}
	return false;
}

void URPGCombatControlComponent::CancelCombatAbilities()
{
	if (!BoundASC.IsValid() || !GetOwner()->HasAuthority()) return;
	TArray<FGameplayAbilitySpecHandle> Handles;
	for (auto& Spec : BoundASC->GetActivatableAbilities())
	{
		if (!RPGCombatControl::IsStunAffectedAbility(Spec.Ability)) continue;
		Spec.InputPressed = false;
		if (Spec.IsActive()) Handles.Add(Spec.Handle);
	}
	// Tags already block reentrant activation. Never cancel UI, passives or death.
	for (auto Handle : Handles)
		if (BoundASC.IsValid() && BoundASC->GetAvatarActor() == GetOwner()) BoundASC->CancelAbilityHandle(Handle);
}

FActiveGameplayEffectHandle URPGCombatControlComponent::ApplyApprovedDamageStun(AActor* Source,
	const FHitResult& Hit, const FGuid& Receipt, float Duration)
{
	AActor* Owner = GetOwner();
	if (bEnding || !IsValid(Owner) || !Owner->HasAuthority() || !Source || !Source->HasAuthority()
		|| Source == Owner || Source->GetWorld() != GetWorld() || Hit.GetActor() != Owner || !Receipt.IsValid()
		|| !RPGCombatControl::IsValidStunDuration(Duration) || Duration <= 0.f
		|| !IsLivingAvatar(Source) || !IsLivingAvatar(Owner)) return {};
	auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Owner);
	if (!ASC) return {};
	InitializeWithAbilitySystem(*ASC);
	if (RecentApprovedHits.Contains(Receipt)) return {};
	if (RecentApprovedHits.Num() >= 64) RecentApprovedHits.RemoveAt(0);
	RecentApprovedHits.Add(Receipt); // A rejected approved hit cannot apply later when immunity ends.
	if (bApplying || IsImmuneTo(ERPGCombatEffectKind::Stun)
		|| HasUncancellableCombatAbility()) return {};
	TGuardValue<bool> Guard(bApplying, true);
	FRPGRidingDamageScope RidingOutcome(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Source), ASC);
	const uint32 Revision = RecoveryRevision();
	const uint32 Epoch = LifetimeEpoch;
	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddInstigator(Source, Source);
	Context.AddSourceObject(this); // Exact ownership also covers reentrant removal before Apply returns.
	Context.AddHitResult(Hit);
	FGameplayEffectSpec Spec(GetDefault<URPGStunEffect>(), Context, 1.f);
	Spec.SetDuration(Duration, true);
	const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
	// Tag/cancellation callbacks can kill, reset, cleanse or replace ActorInfo.
	if (!Handle.IsValid() || !ASC->GetActiveGameplayEffect(Handle)) { RefreshControl(); return {}; }
	if (bEnding || BoundASC.Get() != ASC || !IsLivingAvatar(Owner) || RecoveryRevision() != Revision || LifetimeEpoch != Epoch
		|| HasUncancellableCombatAbility())
	{
		ASC->RemoveActiveGameplayEffect(Handle);
		return {};
	}
	OwnedStuns.Add(Handle);
	if (auto* Removed = ASC->OnGameplayEffectRemoved_InfoDelegate(Handle)) Removed->AddUObject(this, &ThisClass::HandleStunRemoved);
	if (auto* Inhibited = ASC->OnGameplayEffectInhibitionChangedDelegate(Handle)) Inhibited->AddUObject(this, &ThisClass::HandleStunInhibited);
	BoundRecoveryRevision = Revision;
	RidingOutcome.CompleteControl(Handle);
	RefreshControl();
	return Handle;
}

bool URPGCombatControlComponent::RemoveOwnedStun(FActiveGameplayEffectHandle Handle)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid() || !OwnedStuns.Contains(Handle)) return false;
	return BoundASC->RemoveActiveGameplayEffect(Handle);
}

namespace
{
	TOptional<ERPGCombatEffectKind> OwnedDebuffKind(const FGameplayEffectSpec& Spec)
	{
		using Kind = ERPGCombatEffectKind;
		if (Spec.Def == GetDefault<URPGStunEffect>()) return Kind::Stun;
		if (Spec.Def == GetDefault<URPGSlowEffect>()) return Kind::Slow;
		if (Spec.Def == GetDefault<URPGBurnEffect>()) return Kind::Burn;
		if (Spec.Def == GetDefault<URPGDefenseReductionEffect>()) return Kind::DefenseReduction;
		if (Spec.Def == GetDefault<URPGDamageTakenIncreaseEffect>()) return Kind::DamageTakenIncrease;
		if (Spec.Def == GetDefault<URPGAdditionalDebuffEffect>())
			for (const auto Candidate : RPGAdditionalDebuff::Kinds)
				if (Spec.DynamicGrantedTags.HasTagExact(RPGAdditionalDebuff::StatusTag(Candidate))) return Candidate;
		return {};
	}
}

int32 URPGCombatControlComponent::CleanseDebuffs()
{
	return CleanseOwnedDebuffs({});
}

double URPGCombatControlComponent::GetCleanseableDebuffEndWorldTime() const
{
	const AActor* Owner = GetOwner();
	const auto* ASC = BoundASC.Get();
	const UWorld* World = GetWorld();
	if (bEnding || !IsValid(Owner) || !Owner->HasAuthority() || !World || !IsValid(ASC)
		|| ASC->GetAvatarActor() != Owner || !IsLivingAvatar(Owner)) return 0.;
	const double Now = World->GetTimeSeconds();
	double End = 0.;
	// Use the same receiver ownership and effect definitions as CleanseOwnedDebuffs;
	// a foreign GE with the same tag is not a promise that the cleanse can remove it.
	for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const auto* Effect = ASC->GetActiveGameplayEffect(Handle);
		if (!Effect || Effect->bIsInhibited || Effect->Spec.GetContext().GetSourceObject() != this
			|| !OwnedDebuffKind(Effect->Spec).IsSet()) continue;
		if (Effect->GetDuration() == FGameplayEffectConstants::INFINITE_DURATION) return -1.;
		const double EndsAt = Effect->GetEndTime();
		if (FMath::IsFinite(EndsAt) && EndsAt > Now) End = FMath::Max(End, EndsAt);
	}
	return End;
}

int32 URPGCombatControlComponent::CleanseDebuff(ERPGCombatEffectKind Kind)
{
	return CleanseOwnedDebuffs(Kind);
}

int32 URPGCombatControlComponent::CleanseOwnedDebuffs(TOptional<ERPGCombatEffectKind> Requested)
{
	using Kind = ERPGCombatEffectKind;
	auto* Owner = GetOwner();
	auto* ASC = BoundASC.Get();
	if (bEnding || !IsValid(Owner) || !Owner->HasAuthority() || !ASC || !ASC->AbilityActorInfo.IsValid() || ASC->GetAvatarActor() != Owner) return 0;
	const auto Includes = [&Requested](Kind Value) { return !Requested.IsSet() || Requested.GetValue() == Value; };
	const bool bOuter = !bCleanseInProgress;
	TGuardValue<bool> Transaction(bCleanseInProgress, true);
	if (bOuter) bCleanseRemoved = false;
	const uint32 Epoch = LifetimeEpoch;
	const uint32 Recovery = RecoveryRevision();
	const auto IsCurrent = [&]() { return !bEnding && BoundASC.Get() == ASC && IsValid(ASC) && ASC->AbilityActorInfo.IsValid() && ASC->GetAvatarActor() == Owner
		&& LifetimeEpoch == Epoch && RecoveryRevision() == Recovery; };

	TArray<FActiveGameplayEffectHandle> Before;
	for (auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const auto* Effect = ASC->GetActiveGameplayEffect(Handle);
		if (!Effect || Effect->Spec.GetContext().GetSourceObject() != this) continue;
		const auto EffectKind = OwnedDebuffKind(Effect->Spec);
		if (EffectKind.IsSet() && Includes(EffectKind.GetValue())) Before.Add(Handle);
	}
	// Reuse each status's exact ownership and pending-application cleanup.
	// Death, rebind and reset callbacks may invalidate the rest of the transaction.
	if (Includes(Kind::Stun) && IsCurrent()) ClearOwnedStuns();
	if (Includes(Kind::Slow) && IsCurrent()) ClearOwnedSlows();
	if (Includes(Kind::Burn) && IsCurrent()) ClearOwnedBurns();
	if (Includes(Kind::DefenseReduction) && IsCurrent()) ClearOwnedDefenseReductions();
	if (Includes(Kind::DamageTakenIncrease) && IsCurrent()) ClearOwnedDamageTakenIncreases();
	if (IsCurrent())
	{
		if (!Requested.IsSet()) ClearOwnedAdditionalDebuffs();
		else if (RPGAdditionalDebuff::StatusTag(Requested.GetValue()).IsValid()) ClearTimedStatus(Requested.GetValue(), false);
	}
	int32 Removed = 0;
	if (IsValid(ASC)) for (auto Handle : Before) if (!ASC->GetActiveGameplayEffect(Handle)) ++Removed;
	bCleanseRemoved |= Removed > 0;
	if (IsCurrent()) RefreshControl();
	if (bOuter && bCleanseRemoved && IsCurrent() && IsLivingAvatar(Owner) && GetWorld())
	{
		const auto* Clock = GetWorld()->GetGameState();
		MulticastCleanseVisual(Recovery, Clock ? Clock->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds());
	}
	return Removed;
}

void URPGCombatControlComponent::MulticastCleanseVisual_Implementation(uint32 Recovery, double ServerTimestamp)
{
	if (GetNetMode() == NM_DedicatedServer || RecoveryRevision() != Recovery) return;
	const auto* ASC = BoundASC.Get();
	if (!ASC || !ASC->AbilityActorInfo.IsValid() || !IsLivingAvatar(GetOwner())) return;
	if (auto* VFX = GetOwner()->FindComponentByClass<URPGCombatStatusVFXComponent>())
		VFX->PlayCleanseBurst(Recovery, ServerTimestamp);
}

void URPGCombatControlComponent::ClearOwnedStuns()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	auto Handles = OwnedStuns;
	if (BoundASC.IsValid())
		for (auto Handle : BoundASC->GetActiveEffects(FGameplayEffectQuery()))
		{
			const auto* Effect = BoundASC->GetActiveGameplayEffect(Handle);
			if (Effect && Effect->Spec.Def->GetClass() == URPGStunEffect::StaticClass()
				&& Effect->Spec.GetContext().GetSourceObject() == this) Handles.Add(Handle);
		}
	OwnedStuns.Reset();
	for (auto Handle : Handles) if (BoundASC.IsValid()) BoundASC->RemoveActiveGameplayEffect(Handle);
}

void URPGCombatControlComponent::ResetForAvatarReuse()
{
	ResetAirborneDeath();
	++LifetimeEpoch;
	IRPGClassSkillPolicy::NotifyCombatContextChanged(GetOwner(), ERPGClassCombatChange::Revoked);
	if (auto* Shield = GetOwner()->FindComponentByClass<URPGShieldComponent>()) Shield->ClearShields();
	if (auto* Meter = GetOwner()->FindComponentByClass<URPGCombatContributionComponent>()) Meter->ResetForAvatarReuse();
	EndKnockback(ERPGKnockbackEndReason::LifeChanged);
	EndAirborne(ERPGAirborneEndReason::LifeChanged);
	RecentAirborneHits.Reset();
	RecentKnockbackHits.Reset();
	ClearOwnedStuns();
	ClearOwnedStaggers();
	RecentApprovedHits.Reset();
	RecentStaggerHits.Reset();
	ClearOwnedSlows();
	ClearOwnedBurns();
	ClearOwnedAdditionalDebuffs();
	ClearOwnedDefenseReductions();
	ClearOwnedDamageTakenIncreases();
	RPGSupportBuff::Remove(BoundASC.Get());
	RecentSlowHits.Reset();
	RecentBurnHits.Reset();
	RecentAdditionalHits.Reset();
	RecentDefenseReductionHits.Reset();
	RecentDamageTakenIncreaseHits.Reset();
	ClearAbilityImmunities();
	BoundRecoveryRevision = RecoveryRevision();
	RefreshControl();
	if (auto* VFX = GetOwner()->FindComponentByClass<URPGCombatStatusVFXComponent>())
	{
		VFX->ResetPresentation();
		if (BoundASC.IsValid()) VFX->InitializeWithAbilitySystem(*BoundASC);
	}
}

void URPGCombatControlComponent::HandleStunRemoved(const FGameplayEffectRemovalInfo& Info)
{
	if (Info.ActiveEffect) OwnedStuns.Remove(Info.ActiveEffect->Handle);
	RefreshControl();
}

void URPGCombatControlComponent::HandleStunInhibited(FActiveGameplayEffectHandle, bool) { RefreshControl(); }
void URPGCombatControlComponent::HandleTagChanged(FGameplayTag, int32) { RefreshControl(); }
void URPGCombatControlComponent::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	if (GetOwner()->HasAuthority() && Data.OldValue > 0.f && Data.NewValue <= 0.f)
	{
		++LifetimeEpoch;
		IRPGClassSkillPolicy::NotifyCombatContextChanged(GetOwner(), ERPGClassCombatChange::Revoked);
		if (auto* Shield = GetOwner()->FindComponentByClass<URPGShieldComponent>()) Shield->ClearShields();
		if (auto* Meter = GetOwner()->FindComponentByClass<URPGCombatContributionComponent>()) Meter->ResetForAvatarReuse();
	}
	RefreshControl();
}

void URPGCombatControlComponent::RefreshControl()
{
	if (bEnding || bRefreshing || !BoundASC.IsValid()) return;
	TGuardValue<bool> Guard(bRefreshing, true);
	const bool bLiving = IsLivingAvatar(GetOwner());
	if (GetOwner()->HasAuthority() && (!bLiving || BoundRecoveryRevision != RecoveryRevision()))
	{
		EndKnockback(ERPGKnockbackEndReason::LifeChanged);
		EndAirborne(ERPGAirborneEndReason::LifeChanged);
		ClearOwnedStuns();
		ClearOwnedStaggers();
		ClearOwnedSlows();
		ClearOwnedBurns();
		ClearOwnedAdditionalDebuffs();
		ClearOwnedDefenseReductions();
		ClearOwnedDamageTakenIncreases();
		RPGSupportBuff::Remove(BoundASC.Get());
		ClearAbilityImmunities();
	}
	if (GetOwner()->HasAuthority() && RPGStagger::HasHigherControl(GetOwner())) ClearOwnedStaggers();
	bool bNow = bLiving && RPGCombatControl::IsActionBlocked(GetOwner());
	const bool bEntering = bNow && !bActiveControl;
	bActiveControl = bNow;
	if (bEntering && GetOwner()->HasAuthority())
	{
		CancelCombatAbilities();
		if (bEnding) return;
		if (auto* Pawn = Cast<APawn>(GetOwner()))
			if (auto* AI = Cast<AAIController>(Pawn->GetController())) AI->StopMovement();
		if (auto* Character = Cast<ACharacter>(GetOwner()))
		{
			Character->GetCharacterMovement()->Velocity.X = Character->GetCharacterMovement()->Velocity.Y = 0.f;
			Character->ConsumeMovementInputVector();
		}
		if (!IsLivingAvatar(GetOwner()) || BoundRecoveryRevision != RecoveryRevision()) { ClearOwnedStuns(); ClearOwnedStaggers(); }
		bNow = IsLivingAvatar(GetOwner()) && RPGCombatControl::IsActionBlocked(GetOwner());
		bActiveControl = bNow;
	}
	if (GetOwner()->HasAuthority())
	{
		const bool bStunned = IsLivingAvatar(GetOwner()) && RPGCombatControl::IsStunned(GetOwner());
		double End = 0.0;
		if (bStunned)
		{
			const float Now = GetWorld()->GetTimeSeconds();
			for (auto Handle : BoundASC->GetActiveEffects(FGameplayEffectQuery()))
			{
				const auto* Effect = BoundASC->GetActiveGameplayEffect(Handle);
				if (!Effect || Effect->bIsInhibited) continue;
				FGameplayTagContainer Granted;
				Effect->Spec.GetAllGrantedTags(Granted);
				if (Granted.HasTagExact(RPGCombatControl::StunTag()) && Effect->GetDuration() > 0.f)
					End = FMath::Max(End, double(Now + Effect->GetTimeRemaining(Now)));
			}
		}
		if (StunState.bActive != bStunned || FMath::Abs(StunState.EndServerTime - End) > .02 || StunState.RecoveryRevision != RecoveryRevision())
		{
			StunState.bActive = bStunned;
			StunState.EndServerTime = End;
			StunState.RecoveryRevision = RecoveryRevision();
			++StunState.Revision;
			GetOwner()->ForceNetUpdate();
			OnStunStateChanged.Broadcast(StunState);
		}
	}
	RefreshStaggerState();
	RefreshDefenseReductions();
	RefreshDamageTakenIncreases();
	RefreshSlowState();
	RefreshBurnState();
	RefreshAbilityImmunities();
	SetComponentTickEnabled(bNow || !OwnedStuns.IsEmpty() || StunState.bActive || KnockbackState.bActive || AirborneState.IsActive()
		|| !OwnedSlows.IsEmpty() || SlowState.bActive || !AbilityImmunities.IsEmpty() || !OwnedBurns.IsEmpty() || !OwnedAdditionalDebuffs.IsEmpty() || BurnState.Stacks > 0 || HasMontageImmunityTracking() || StaggerState.bActive || !OwnedStaggers.IsEmpty() || !OwnedDefenseReductions.IsEmpty() || !OwnedDamageTakenIncreases.IsEmpty());
	UpdateStaggerPose();
	UpdateVisual();
	UpdateSlowVisual();
	UpdateBurnVisual();
}

void URPGCombatControlComponent::OnRep_StunState()
{
	OnStunStateChanged.Broadcast(StunState);
	SetComponentTickEnabled(StunState.bActive || KnockbackState.bActive || AirborneState.IsActive() || SlowState.bActive || BurnState.Stacks > 0 || HasMontageImmunityTracking() || StaggerState.bActive || !OwnedStaggers.IsEmpty() || !OwnedDefenseReductions.IsEmpty() || !OwnedDamageTakenIncreases.IsEmpty());
	UpdateStaggerPose();
	UpdateVisual();
}

void URPGCombatControlComponent::UpdateVisual()
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	const auto* State = GetWorld()->GetGameState();
	const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const bool bCanShow = !bEnding && StunState.bActive && IsLivingAvatar(GetOwner())
		&& StunState.RecoveryRevision == RecoveryRevision() && (StunState.EndServerTime == 0.0 || Now < StunState.EndServerTime);
	if (!bCanShow)
	{
		if (StunVisualInstance) { StunVisualInstance->DestroyComponent(); StunVisualInstance = nullptr; }
		return;
	}
	if (StunVisualInstance) return;
	auto* Character = Cast<ACharacter>(GetOwner());
	UNiagaraSystem* System = StunVisual.Get();
	if (Character && System)
		StunVisualInstance = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Character->GetRootComponent(), NAME_None,
			FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f), FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset, false, true, ENCPoolMethod::None, false);
}

void URPGCombatControlComponent::TickComponent(float DeltaTime, ELevelTick Type, FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, Type, Function);
	RefreshMontageImmunity();
	RefreshControl();
	TickKnockback();
	TickAirborne();
	TickBurns();
}

void URPGCombatControlComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnding = true;
	ResetAirborneDeath();
	if (StunVisualLoadHandle)
	{
		StunVisualLoadHandle->CancelHandle();
		StunVisualLoadHandle.Reset();
	}
	EndKnockback(ERPGKnockbackEndReason::LifeChanged);
	EndAirborne(ERPGAirborneEndReason::LifeChanged);
	Unbind();
	ClearOwnedStuns();
	ClearOwnedStaggers();
	ClearOwnedSlows();
	ClearOwnedBurns();
	ClearOwnedAdditionalDebuffs();
	ClearOwnedDefenseReductions();
	ClearOwnedDamageTakenIncreases();
	RPGSupportBuff::Remove(BoundASC.Get());
	ClearAbilityImmunities();
	UpdateSlowVisual();
	UpdateBurnVisual();
	StopStaggerPose();
	if (StunVisualInstance) { StunVisualInstance->DestroyComponent(); StunVisualInstance = nullptr; }
	BoundASC.Reset();
	Super::EndPlay(Reason);
}
