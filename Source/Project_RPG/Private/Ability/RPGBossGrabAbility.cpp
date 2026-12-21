#include "Ability/RPGBossGrabAbility.h"

#include "AI/RPGBossGrabHold.h"
#include "AI/RPGBossThreatComponent.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameplayEffect.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(GrabAction, "Boss.Action.Grab");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(GrabCooldown, "Cooldown.Boss.Grab");
	constexpr float Windup = 1.15f;
	constexpr float Reach = 280.f;
	constexpr float SlamTravel = .35f;
}

URPGBossGrabAbility::URPGBossGrabAbility()
{
	PatternCooldownTag = GrabCooldown;
	PatternCooldownSeconds = 18.f;
	static ConstructorHelpers::FClassFinder<UGameplayEffect> Damage(TEXT("/Game/Blueprints/Character/Shared/GameplayEffect/GE_Shared_ApplyDamage"));
	SlamEffect = Damage.Class;
}

bool URPGBossGrabAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
	if (!Super::CanActivateAbility(Handle, Info, Source, Target, Relevant)) return false;
	const auto* BossCharacter = Cast<ACharacter>(Info->AvatarActor.Get());
	const auto* Threats = BossCharacter ? BossCharacter->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	const auto* Receiver = BossCharacter ? BossCharacter->FindComponentByClass<URPGCombatContributionComponent>() : nullptr;
	const APawn* Aim = Threats ? Threats->GetCurrentTarget() : nullptr;
	const auto* Encounter = BossCharacter ? BossCharacter->FindComponentByClass<URPGBossAIComponent>() : nullptr;
	return Encounter && Encounter->GetBossState().PhaseIndex == 0 && Aim && Receiver && !Receiver->GetReceiverProfile().bEnabled && ReachMontage && SlamEffect
		&& ReachTime > 0.f && ReachTime + 1.f < ReachMontage->GetPlayLength()
		&& !ReachMontage->HasRootMotion() && BossCharacter->GetMesh()->DoesSocketExist(URPGBossGrabHold::WeaponBone)
		&& FVector::DistSquared2D(BossCharacter->GetActorLocation(), Aim->GetActorLocation()) <= FMath::Square(Reach)
		&& BossCharacter->GetController()->LineOfSightTo(Aim);
}

void URPGBossGrabAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	const uint64 Serial = GetBossExecutionSerial();
	ACharacter* BossCharacter = CastChecked<ACharacter>(GetAvatarActorFromActorInfo());
	FTransform Frame;
	const bool bReady = IsBossExecutionValid() && CommitAbility(Handle, Info, Activation) &&
		GetBossExecutionSerial() == Serial && LockBossAttackFrame(Frame);
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	if (!bReady) { Finish(true); return; }
	CatchQuery = {};
	CatchQuery.SourceActor = BossCharacter;
	CatchQuery.QueryTransform = Frame;
	auto& Profile = CatchQuery.Profile;
	Profile.Shape.Type = ERPGHitQueryShape::Box;
	Profile.Shape.BoxHalfExtent = FVector(Reach * .5f, 46.f, 100.f);
	Profile.Shape.LocalOffset.X = Reach * .5f;
	Profile.Filter.TargetPointMode = ERPGHitQueryTargetPointMode::ActorOrigin;
	Profile.Filter.bRequireLineOfSight = true;
	Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Death);
	Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Invincible);
	const int32 Seq = StartBossTelegraphForHitQuery(GrabAction, CatchQuery.QueryTransform, Profile, Windup);
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	if (!Seq) { Finish(true); return; }
	TelegraphSequence = Seq;
	GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &ThisClass::Catch, Serial), Windup, false);
	auto* Mesh = BossCharacter->GetMesh();
	SavedAnimTickOption = Mesh->VisibilityBasedAnimTickOption;
	bOwnsAnimTick = true;
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (GetAbilitySystemComponentFromActorInfo()->PlayMontage(this, Activation, ReachMontage, ReachTime / Windup) <= 0)
		Finish(true);
}

void URPGBossGrabAbility::Catch(uint64 Serial)
{
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	auto* BossCharacter = CastChecked<ACharacter>(GetAvatarActorFromActorInfo());
	const auto* AI = BossCharacter->FindComponentByClass<URPGBossAIComponent>();
	if (!IsBossExecutionValid() || !AI || AI->GetTelegraphState().Sequence != TelegraphSequence || !FinishBossTelegraph())
	{ Finish(true); return; }
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	TArray<FRPGHitQueryResult> Hits;
	auto* Queries = GetWorld()->GetSubsystem<URPGHitQuerySubsystem>();
	auto* Threats = BossCharacter->FindComponentByClass<URPGBossThreatComponent>();
	auto* Receiver = BossCharacter->FindComponentByClass<URPGCombatContributionComponent>();
	if (!Threats || !Receiver || Receiver->GetReceiverProfile().bEnabled || !Queries) { Finish(true); return; }
	Queries->ExecuteHitQuery(CatchQuery, Hits);
	const FVector Hilt = URPGBossGrabHold::GetBladePoint(*BossCharacter, 0.f);
	const FVector Tip = URPGBossGrabHold::GetBladePoint(*BossCharacter, 1.f);
	for (const auto& Hit : Hits)
	{
		auto* Player = Cast<ACharacter>(Hit.TargetActor);
		auto* Candidate = Player ? Player->FindComponentByClass<URPGBossGrabHold>() : nullptr;
		if (!Candidate || Threats->GetThreatForTarget(Player) <= 0) continue;
		const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
		const FVector Axis = Capsule->GetUpVector() * (Capsule->GetScaledCapsuleHalfHeight() - Capsule->GetScaledCapsuleRadius());
		FVector OnBlade, OnCapsule;
		FMath::SegmentDistToSegmentSafe(Hilt, Tip, Player->GetActorLocation() - Axis,
			Player->GetActorLocation() + Axis, OnBlade, OnCapsule);
		if (FVector::DistSquared(OnBlade, OnCapsule) > FMath::Square(Capsule->GetScaledCapsuleRadius() + 4.f)) continue;
		const bool bCaught = Candidate->BeginHold(*BossCharacter);
		if (!IsActive() || GetBossExecutionSerial() != Serial)
		{
			if (bCaught) Candidate->Release(Candidate->GetState().Sequence);
			return;
		}
		if (!bCaught) continue;
		Hold = Candidate;
		HoldSequence = Candidate->GetState().Sequence;
		VictimController = Player->GetController();
		break;
	}
	if (!Hold.IsValid())
	{
		auto* ASC = GetAbilitySystemComponentFromActorInfo();
		if (ASC->GetAnimatingAbility() == this) ASC->CurrentMontageSetPlayRate(-2.5f);
		GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &ThisClass::Finish, false), .5f, false);
		return;
	}
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC->GetAnimatingAbility() == this) ASC->CurrentMontageSetPlayRate(1.f);
	PreviousProfile = Receiver->GetReceiverProfile();
	auto Profile = PreviousProfile;
	Profile.bEnabled = true;
	Profile.StaggerThreshold = RescueStagger;
	Profile.PartBreakThreshold = 0;
	Meter = Receiver;
	MeterGeneration = Receiver->GetContributionState().Generation + 1;
	bRescued = false;
	if (!Receiver->ConfigureForNewAttempt(Profile)) { Finish(true); return; }
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	Receiver->OnContributionChanged.AddUniqueDynamic(this, &ThisClass::OnContribution);
	GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &ThisClass::CheckHold, Serial), .033f, true);
}

URPGCombatContributionComponent* URPGBossGrabAbility::FindRescueMeter(APawn* Rescuer, APawn* Target)
{
	if (!IsValid(Rescuer) || !IsValid(Target) || !Target->HasAuthority() || !Rescuer->HasAuthority()
		|| Target->GetWorld() != Rescuer->GetWorld() || !Target->GetWorld()) return nullptr;
	auto* Receiver = Target->FindComponentByClass<URPGCombatContributionComponent>();
	if (!IsValid(Receiver) || !Receiver->GetReceiverProfile().bEnabled) return nullptr;
	const auto* Threats = Target->FindComponentByClass<URPGBossThreatComponent>();
	const auto* ASC = Target->FindComponentByClass<UAbilitySystemComponent>();
	if (!Threats || !ASC || ASC->GetAvatarActor() != Target) return nullptr;
	for (const auto& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive()) continue;
		const auto* Grab = Cast<URPGBossGrabAbility>(Spec.GetPrimaryInstance());
		if (!Grab || !Grab->IsBossExecutionValid() || Grab->bRescued || Grab->bSlamming
			|| Grab->Meter.Get() != Receiver || Grab->MeterGeneration != Receiver->GetContributionState().Generation) continue;
		const auto* Capture = Grab->Hold.Get();
		auto* Victim = Capture ? Cast<APawn>(Capture->GetOwner()) : nullptr;
		if (IsValid(Victim) && Victim != Rescuer && Capture->IsHeld() && Capture->GetState().Boss == Target
			&& Capture->GetState().Sequence == Grab->HoldSequence && Victim->GetAttachParentActor() == Target
			&& Grab->VictimController.IsValid() && Victim->GetController() == Grab->VictimController.Get()
			&& Target->GetWorld()->GetTimeSeconds() < Capture->GetState().Deadline && Threats->GetThreatForTarget(Victim) > 0)
			return Receiver;
	}
	return nullptr;
}

void URPGBossGrabAbility::OnContribution(FRPGCombatContributionState State)
{
	if (Hold.IsValid() && State.Generation == MeterGeneration && State.bStaggerComplete
		&& GetWorld()->GetTimeSeconds() < Hold->GetState().Deadline)
	{
		bRescued = true;
		UE_LOG(LogTemp, Verbose, TEXT("Grab rescue threshold reached: stagger=%.1f/%.1f"), State.Stagger, State.StaggerThreshold);
	}
}

void URPGBossGrabAbility::CheckHold(uint64 Serial)
{
	if (!IsActive() || GetBossExecutionSerial() != Serial) return;
	auto* BossCharacter = GetAvatarActorFromActorInfo();
	auto* Player = Hold.IsValid() ? Cast<APawn>(Hold->GetOwner()) : nullptr;
	const auto* Threats = BossCharacter ? BossCharacter->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	if (!IsBossExecutionValid() || !IsValid(Player) || !VictimController.IsValid() || Player->GetController() != VictimController.Get()
		|| !Threats || Threats->GetThreatForTarget(Player) <= 0 || !Hold->IsHeld() || Hold->GetState().Sequence != HoldSequence
		|| Player->GetAttachParentActor() != BossCharacter || !Meter.IsValid() || Meter->GetContributionState().Generation != MeterGeneration)
	{ Finish(true); return; }
	const double Remaining = Hold->GetState().Deadline - GetWorld()->GetTimeSeconds();
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	auto* Anim = CastChecked<ACharacter>(BossCharacter)->GetMesh()->GetAnimInstance();
	if (bRescued)
	{
		if (ASC->GetAnimatingAbility() == this && Anim && Anim->Montage_GetPosition(ReachMontage) > ReachTime + .05f)
		{
			if (Anim->Montage_GetPlayRate(ReachMontage) >= 0.f) ASC->CurrentMontageSetPlayRate(-2.f);
			return;
		}
		Hold->Release(HoldSequence, true);
		Finish(false);
		return;
	}
	if (Remaining <= 0 && !bSlamming)
	{
		bSlamming = true;
		if (ASC->GetAnimatingAbility() == this) ASC->CurrentMontageSetPlayRate(1.5f);
	}
	else if (!bSlamming && GetWorld()->GetTimeSeconds() - Hold->GetState().StartTime >= .45
		&& ASC->GetAnimatingAbility() == this)
	{
		if (Anim && Anim->Montage_GetPlayRate(ReachMontage) > 0.f)
			ASC->CurrentMontageSetPlayRate(0.f);
	}
	if (Remaining <= -SlamTravel)
	{
		GetWorld()->GetTimerManager().ClearTimer(Timer);
		Slam(*Player);
		if (!IsActive() || GetBossExecutionSerial() != Serial) return;
		if (Hold.IsValid() && Hold->IsHeld() && Hold->GetState().Sequence == HoldSequence)
		{
			Hold->Release(HoldSequence, true);
			if (auto* Character = Cast<ACharacter>(Player); IsValid(Character) && !Character->GetAttachParentActor())
				Character->LaunchCharacter(BossCharacter->GetActorRightVector() * 520.f + FVector::UpVector * 210.f, true, true);
		}
		Finish(false);
	}
}

void URPGBossGrabAbility::Slam(APawn& Victim)
{
	FRPGHitQueryContext Query;
	Query.SourceActor = GetAvatarActorFromActorInfo();
	// This is the already attached victim, not a new ground attack at the player's position.
	auto* BossCharacter = Cast<ACharacter>(Query.SourceActor);
	if (!BossCharacter || Victim.GetAttachParentActor() != BossCharacter) return;
	const FVector Hilt = URPGBossGrabHold::GetBladePoint(*BossCharacter, 0.f);
	const FVector Blade = URPGBossGrabHold::GetBladePoint(*BossCharacter, 1.f) - Hilt;
	Query.QueryTransform = FTransform(Blade.Rotation(), Hilt);
	Query.Profile.Shape.Type = ERPGHitQueryShape::LineSweep;
	Query.Profile.Shape.Length = Blade.Size();
	Query.Profile.Shape.Radius = 110.f;
	Query.Profile.Filter.TargetPointMode = ERPGHitQueryTargetPointMode::ActorOrigin;
	Query.Profile.Filter.BlockedTargetTags = CatchQuery.Profile.Filter.BlockedTargetTags;
	TArray<FRPGHitQueryResult> Hits;
	auto* Queries = GetWorld()->GetSubsystem<URPGHitQuerySubsystem>();
	if (!Queries || !Queries->ExecuteHitQuery(Query, Hits)) return;
	for (const auto& Hit : Hits)
	{
		if (Hit.TargetActor != &Victim || Hit.HitResult.GetActor() != &Victim) continue;
		FRPGSkillSecurityProfile Security;
		Security.MaximumServerHitDistance = 500.f;
		const auto Spec = MakeEnemyDamageEffectSpecHandle(SlamEffect, FScalableFloat(20.f));
		URPGAbilityFunctionLibrary::ApplyGameplayEffectSpecHandleToServerHit(Query.SourceActor, Hit.HitResult, Spec, Security);
		return;
	}
}

void URPGBossGrabAbility::Finish(bool bCancelled)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bCancelled);
}

void URPGBossGrabAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(Timer);
	if (Meter.IsValid())
	{
		Meter->OnContributionChanged.RemoveDynamic(this, &ThisClass::OnContribution);
		if (Meter->GetContributionState().Generation == MeterGeneration)
			Meter->ConfigureForNewAttempt(PreviousProfile);
	}
	Meter.Reset();
	if (Hold.IsValid()) Hold->Release(HoldSequence);
	Hold.Reset();
	VictimController.Reset();
	bRescued = bSlamming = false;
	CatchQuery = {};
	if (auto* ASC = Info->AbilitySystemComponent.Get(); ASC && ASC->GetAnimatingAbility() == this)
	{
		ASC->CurrentMontageStop(.12f);
		ASC->ClearAnimatingAbility(this);
	}
	if (auto* BossCharacter = Cast<ACharacter>(Info->AvatarActor.Get()); bOwnsAnimTick && BossCharacter
		&& BossCharacter->GetMesh()->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones)
		BossCharacter->GetMesh()->VisibilityBasedAnimTickOption = SavedAnimTickOption;
	bOwnsAnimTick = false;
	Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

