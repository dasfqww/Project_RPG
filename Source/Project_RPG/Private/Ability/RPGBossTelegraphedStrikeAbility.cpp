#include "Ability/RPGBossTelegraphedStrikeAbility.h"

#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossPatternExecutor.h"
#include "AI/RPGBossTelegraphShape.h"
#include "AI/RPGBossThreatComponent.h"
#include "Combat/HitQuery/RPGHitQueryTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Security/RPGSecurityTypes.h"

namespace
{
	bool IsStrikeTargetInRange(const APawn* Avatar, const APawn* Target, float MaximumDistance)
	{
		if (!IsValid(Avatar) || !IsValid(Target) || !FMath::IsFinite(MaximumDistance) || MaximumDistance <= 0.f) { return false; }
		// Reuse the damage validator's bounds allowance; do not tighten reach for large targets.
		FRPGCombatHitSecuritySample Sample;
		Sample.SourceLocation = Avatar->GetActorLocation();
		Target->GetActorBounds(true, Sample.TargetBoundsOrigin, Sample.TargetBoundsExtent, false);
		Sample.ImpactPoint = Sample.TargetBoundsOrigin;
		Sample.MaximumDistance = MaximumDistance;
		Sample.HitLocationTolerance = 0.f;
		return FRPGSecurityValidationMath::ValidateCombatHit(Sample).bValid;
	}
}

bool URPGBossTelegraphedStrikeAbility::BuildStrikeHitProfile(FRPGHitQueryProfile& Out, bool bSecondImpact) const
{
	Out = {};
	if (bSecondImpact) Out.Shape = SecondHitShape;
	else if (bUseCustomHitShape) Out.Shape = HitShape;
	else
	{
		if (!FMath::IsFinite(Radius) || Radius <= 0.f || Radius > 2500.f) return false;
		Out.Shape.Type = ERPGHitQueryShape::Sphere;
		Out.Shape.Radius = Radius;
	}
	Out.Filter.TeamRule = ERPGHitQueryTeamRule::HostileOnly;
	// The decal describes the position of the character, independent of capsule/body size.
	Out.Filter.TargetPointMode = ERPGHitQueryTargetPointMode::ActorOrigin;
	Out.Filter.MaxResults = 0;
	FRPGBossTelegraphGeometry Geometry;
	Geometry.bEnabled = true;
	Geometry.Shape = Out.Shape;
	FRPGBossTelegraphFootprint Footprint;
	return FRPGBossTelegraphFootprint::Build(Geometry, Footprint);
}

bool URPGBossTelegraphedStrikeAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	FString ProfileError;
	const APawn* Avatar = ActorInfo ? Cast<APawn>(ActorInfo->AvatarActor.Get()) : nullptr;
	const URPGBossAIComponent* BossStateComponent = Avatar ? Avatar->FindComponentByClass<URPGBossAIComponent>() : nullptr;
	const URPGBossThreatComponent* TargetSelection = Avatar ? Avatar->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	const UGameplayEffect* Effect = DamageEffectClass ? DamageEffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
	const float Damage = BaseDamage.GetValueAtLevel(GetAbilityLevel());
	FRPGHitQueryProfile Profile;
	return BossStateComponent && !BossStateComponent->GetTelegraphState().bActive &&
		ActionTag.IsValid() && FMath::IsFinite(WindupSeconds) && WindupSeconds >= .01f &&
		WindupSeconds <= 120.f && BuildStrikeHitProfile(Profile) &&
		FMath::IsFinite(Damage) && Damage > 0.f && SecurityProfile.bRequireAuthorityHitQuery &&
		FMath::IsFinite(RecoverySeconds) && RecoverySeconds >= 0.f && RecoverySeconds <= 5.f &&
		FMath::IsFinite(SecondImpactDelaySeconds) && (SecondImpactDelaySeconds == 0.f ||
			(BuildStrikeHitProfile(Profile, true) && SecondImpactDelaySeconds >= .01f &&
			 SecondImpactDelaySeconds < RecoverySeconds && SecurityProfile.MaximumHitsPerActivation >= 2)) &&
		(!PresentationMontage || (!PresentationMontage->HasRootMotion() &&
			FMath::IsFinite(PresentationPlayRate) && PresentationPlayRate >= .01f && PresentationPlayRate <= 10.f &&
			PresentationMontage->RateScale > 0.f && PresentationMontage->GetPlayLength() >
			(WindupSeconds + SecondImpactDelaySeconds) * PresentationPlayRate * PresentationMontage->RateScale)) &&
		SecurityProfile.IsValid(&ProfileError) && Damage <= SecurityProfile.MaximumDamagePerHit &&
		Effect && Effect->DurationPolicy == EGameplayEffectDurationType::Instant && Effect->Period.GetValueAtLevel(1.f) == 0.f &&
		Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags) &&
		IsValid(TargetSelection) && (BossStateComponent->GetPatternExecutor()->IsPendingContinuation(Handle)
			? SupportsFixedAttackFrame()
			: IsStrikeTargetInRange(Avatar, TargetSelection->GetCurrentTarget(), SecurityProfile.MaximumServerHitDistance));
}

void URPGBossTelegraphedStrikeAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || !IsBossExecutionValid()) { return; }
	APawn* Target = GetBossExecutionTarget();
	UWorld* World = GetWorld();
	const uint64 StartedSerial = GetBossExecutionSerial();
	const APawn* Avatar = Cast<APawn>(GetAvatarActorFromActorInfo());
	// Threat acquisition is not attack reach. Reject before committing costs/cooldown or publishing a warning.
	const auto HasValidAim = [this, Avatar, Target]()
	{
		return IsFixedContinuation() ? SupportsFixedAttackFrame() :
			IsStrikeTargetInRange(Avatar, Target, SecurityProfile.MaximumServerHitDistance);
	};
	const bool bCommitted = World && HasValidAim() && CommitAbility(Handle, ActorInfo, ActivationInfo);
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial) { return; }
	if (!bCommitted || !IsBossExecutionValid() || !HasValidAim())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	FTransform Frame;
	const bool bHasFrame = LockBossAttackFrame(Frame);
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial) return;
	LockedEncounterId = GetBossExecutionEncounterId();
	LockedSecondDelay = SecondImpactDelaySeconds;
	bLockedArea = bHitAllThreatParticipants;
	if (!bHasFrame || !BuildStrikeHitProfile(LockedHitProfile) ||
		(LockedSecondDelay > 0.f && !BuildStrikeHitProfile(LockedSecondProfile, true)))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	LockedQueryTransform = Frame;
	if (bTargetGroundAtPlayer) LockedQueryTransform.SetLocation(Target->GetActorLocation());
	const int32 StartedSequence = StartBossTelegraphForHitQuery(ActionTag, LockedQueryTransform, LockedHitProfile, WindupSeconds);
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial) { return; }
	LockedTelegraphSequence = StartedSequence;
	if (LockedTelegraphSequence == 0)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	World->GetTimerManager().SetTimer(StrikeTimer,
		FTimerDelegate::CreateWeakLambda(this, [this, StartedSerial]() { ResolveStrike(StartedSerial); }),
		WindupSeconds, false);
	// No montage notify may authorize damage or movement. ASC carries montage replication.
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	ExecutionMontage = PresentationMontage;
	if (ASC && PresentationMontage)
	{
		ASC->PlayMontage(this, ActivationInfo, PresentationMontage, PresentationPlayRate);
	}
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial || !IsBossExecutionValid()) { return; }
	if (ASC && WindupCueTag.IsValid())
	{
		FGameplayCueParameters Parameters;
		Parameters.Instigator = GetAvatarActorFromActorInfo();
		Parameters.Location = FRPGHitQueryMath::ResolveShapeTransform(LockedQueryTransform, LockedHitProfile.Shape).GetLocation();
		Parameters.Normal = LockedQueryTransform.GetUnitAxis(EAxis::X);
		ASC->ExecuteGameplayCue(WindupCueTag, Parameters);
	}
}

void URPGBossTelegraphedStrikeAbility::ResolveStrike(uint64 StartedSerial, bool bSecondImpact)
{
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial) { return; }
	APawn* Avatar = Cast<APawn>(GetAvatarActorFromActorInfo());
	const URPGBossAIComponent* BossStateComponent = Avatar ? Avatar->FindComponentByClass<URPGBossAIComponent>() : nullptr;
	const FRPGBossTelegraphState Telegraph = BossStateComponent ? BossStateComponent->GetTelegraphState() : FRPGBossTelegraphState();
	if (!IsBossExecutionValid() || !Telegraph.bActive || Telegraph.EncounterId != LockedEncounterId ||
		Telegraph.Sequence != LockedTelegraphSequence || !FinishBossTelegraph())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	// End listeners may cancel or restart this per-actor ability. Never hit on behalf of the old execution.
	if (!IsActive() || GetBossExecutionSerial() != StartedSerial || !IsBossExecutionValid()) { return; }
	if (bSecondImpact && !BeginSecondDamageWindow())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (bLockedArea)
	{
		TArray<FRPGHitQueryResult> Hits;
		ExecuteAreaServerDamage(LockedQueryTransform, LockedHitProfile,
			DamageEffectClass, BaseDamage, SecurityProfile, Hits);
	}
	else
	{
		FRPGHitQueryResult Hit;
		ExecuteTargetedServerDamage(LockedQueryTransform, LockedHitProfile,
			DamageEffectClass, BaseDamage, SecurityProfile, Hit);
	}
	if (IsActive() && GetBossExecutionSerial() == StartedSerial)
	{
		if (!bSecondImpact && LockedSecondDelay > 0.f && IsBossExecutionValid())
		{
			LockedHitProfile = LockedSecondProfile;
			const int32 Sequence = StartBossTelegraphForHitQuery(ActionTag, LockedQueryTransform, LockedHitProfile, LockedSecondDelay);
			if (!IsActive() || GetBossExecutionSerial() != StartedSerial) return;
			if (Sequence == 0)
			{
				EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
				return;
			}
			LockedTelegraphSequence = Sequence;
			GetWorld()->GetTimerManager().SetTimer(StrikeTimer,
				FTimerDelegate::CreateWeakLambda(this, [this, StartedSerial]() { ResolveStrike(StartedSerial, true); }),
				LockedSecondDelay, false);
			return;
		}
		const float RemainingRecovery = RecoverySeconds - (bSecondImpact ? LockedSecondDelay : 0.f);
		if (RemainingRecovery > 0.f && IsBossExecutionValid())
		{
			GetWorld()->GetTimerManager().SetTimer(StrikeTimer,
				FTimerDelegate::CreateWeakLambda(this, [this, StartedSerial]()
				{
					if (IsActive() && GetBossExecutionSerial() == StartedSerial)
						EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !IsBossExecutionValid());
				}), RemainingRecovery, false);
			return;
		}
		// A completed swing may miss; BT completion is not a hit confirmation.
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void URPGBossTelegraphedStrikeAbility::EndAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo)) { return; }
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(StrikeTimer); }
	LockedTelegraphSequence = 0;
	LockedEncounterId = 0;
	StopStrikePresentation();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void URPGBossTelegraphedStrikeAbility::StopStrikePresentation()
{
	UAnimMontage* Montage = ExecutionMontage.Get();
	ExecutionMontage.Reset();
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	// A death/hit reaction or a subsequent execution owns its own montage.
	if (ASC && Montage && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == Montage)
	{
		ASC->CurrentMontageStop(.1f);
		ASC->ClearAnimatingAbility(this);
	}
}
