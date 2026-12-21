#include "AI/RPGBossPatternExecutor.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossDefinition.h"
#include "AI/RPGBossThreatComponent.h"
#include "Ability/RPGBossGameplayAbility.h"
#include "Ability/RPGBossTelegraphedStrikeAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogBossPatterns, Log, All);

URPGBossAIComponent* URPGBossPatternExecutor::GetBoss() const { return GetTypedOuter<URPGBossAIComponent>(); }
UAbilitySystemComponent* URPGBossPatternExecutor::GetASC() const
{
	const URPGBossAIComponent* Boss = GetBoss();
	return Boss ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Boss->GetOwner()) : nullptr;
}
bool URPGBossPatternExecutor::IsCurrent(int32 Revision) const
{
	const URPGBossAIComponent* Boss = GetBoss();
	return Boss && IsValid(Boss->GetOwner()) && !Boss->GetOwner()->IsActorBeingDestroyed() &&
		Boss->GetOwner()->HasAuthority() && Boss->CanStartPattern(Revision);
}
const FRPGBossPatternDefinition* URPGBossPatternExecutor::Find(FGameplayTag PatternId) const
{
	const URPGBossAIComponent* Boss = GetBoss();
	const FRPGBossPhaseDefinition* Phase = Boss ? Boss->GetActivePhaseDefinition() : nullptr;
	if (!Phase || !PatternId.IsValid()) return nullptr;
	if (Phase->PhaseEntryPattern.PatternId == PatternId) return &Phase->PhaseEntryPattern;
	return Phase->Patterns.FindByPredicate([PatternId](const auto& Entry) { return Entry.PatternId == PatternId; });
}
const URPGBossPatternSettings* URPGBossPatternExecutor::GetPendingSettings(FGameplayAbilitySpecHandle Handle) const
{
	return (bQuerying || bLaunching) && PendingHandle == Handle && IsCurrent(PendingRevision) ? Pending.Settings.Get() : nullptr;
}
bool URPGBossPatternExecutor::IsPendingContinuation(FGameplayAbilitySpecHandle Handle) const
{
	return (bQuerying || bLaunching) && PendingHandle == Handle && Handle.IsValid() &&
		Result == ERPGBossPatternResult::Running && StepIndex > 0 && bFrameLocked && IsCurrent(PendingRevision);
}

bool URPGBossPatternExecutor::Query(const FRPGBossPatternDefinition& Entry, int32 Revision, FGameplayAbilitySpecHandle& OutHandle, bool bContinuation)
{
	OutHandle = {};
	UAbilitySystemComponent* ASC = GetASC();
	if (bQuerying || bLaunching || ActiveHandle.IsValid() || !IsCurrent(Revision) || !ASC || !ASC->AbilityActorInfo.IsValid() ||
		(Result == ERPGBossPatternResult::Running) != bContinuation) return false;
	if (!bContinuation)
	{
		for (const auto& FollowUp : Entry.FollowUpStrikes)
		{
			const auto* Next = ASC->FindAbilitySpecFromClass(FollowUp);
			if (!Next || Next->IsActive() || !Next->GetPrimaryInstance()) return false;
		}
	}
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(Entry.AbilityClass);
	UGameplayAbility* Ability = Spec ? Spec->GetPrimaryInstance() : nullptr;
	if (!Cast<URPGBossGameplayAbility>(Ability) || Spec->IsActive()) return false;
	if (!Entry.FollowUpStrikes.IsEmpty())
	{
		const auto* Strike = Cast<URPGBossTelegraphedStrikeAbility>(Ability);
		if (!Strike || !Strike->SupportsFixedAttackFrame()) return false;
	}
	FText Error;
	if (!CastChecked<URPGBossGameplayAbility>(Ability)->ValidatePatternSettings(Entry.Settings, Error)) return false;
	TGuardValue<bool> QueryGuard(bQuerying, true);
	Pending = Entry;
	PendingRevision = Revision;
	PendingHandle = Spec->Handle;
	const FGameplayAbilitySpecHandle Handle = Spec->Handle;
	const bool bEligible = Ability->CanActivateAbility(Handle, ASC->AbilityActorInfo.Get());
	// A controller switch can reset the executor without changing the encounter revision.
	const bool bStillPending = PendingHandle == Handle && PendingRevision == Revision;
	Pending = {}; PendingHandle = {}; PendingRevision = INDEX_NONE;
	if (!bStillPending || !IsCurrent(Revision) || GetASC() != ASC ||
		(Result == ERPGBossPatternResult::Running) != bContinuation) return false;
	const FGameplayAbilitySpec* Current = ASC->FindAbilitySpecFromHandle(Handle);
	if (!bEligible || !Current || Current->GetPrimaryInstance() != Ability || Current->IsActive()) return false;
	OutHandle = Handle;
	return true;
}
FGameplayAbilitySpecHandle URPGBossPatternExecutor::Select(FGameplayTag& OutPatternId)
{
	const auto* Boss = GetBoss();
	const auto* Threat = Boss && Boss->GetOwner() ? Boss->GetOwner()->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	const FGameplayTag Intent = PreparedId;
	PreparedId = {};
	if (Intent.IsValid() && Threat && PreparedTarget.IsValid() && Threat->GetCurrentTarget() == PreparedTarget.Get())
	{
		const int32 Revision = Boss->GetBossState().Revision;
		FGameplayAbilitySpecHandle Candidate;
		if (const auto* Entry = Find(Intent); Entry && Query(*Entry, Revision, Candidate))
		{
			OutPatternId = Intent;
			return Candidate;
		}
		if (!IsCurrent(Revision)) { OutPatternId = {}; return {}; }
	}
	return Choose(OutPatternId, false);
}

bool URPGBossPatternExecutor::PrepareApproach(APawn* Target)
{
	PreparedId = {};
	PreparedTarget = Target;
	const auto* Boss = GetBoss();
	const auto* Threat = Boss && Boss->GetOwner() ? Boss->GetOwner()->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	return IsValid(Target) && Threat && Threat->GetCurrentTarget() == Target && Choose(PreparedId, true).IsValid();
}

FGameplayAbilitySpecHandle URPGBossPatternExecutor::Choose(FGameplayTag& OutPatternId, bool bApproaching)
{
	OutPatternId = {};
	const URPGBossAIComponent* Boss = GetBoss();
	const FRPGBossPhaseDefinition* Phase = Boss ? Boss->GetActivePhaseDefinition() : nullptr;
	if (!Phase || Phase->bSuspendCombatAI || Phase->Patterns.IsEmpty() || bQuerying || bLaunching ||
		Result == ERPGBossPatternResult::Running) return {};
	const int32 Revision = Boss->GetBossState().Revision;
	const ERPGBossPatternSelection Mode = Phase->PatternSelection;
	FGameplayAbilitySpecHandle Selected;
	double TotalWeight = 0.;
	int32 BestTier = -1;
	const double Now = Boss->GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Phase->Patterns.Num(); ++Index)
	{
		if (Mode == ERPGBossPatternSelection::Sequence && Index != NextSequenceIndex) continue;
		if (bApproaching && !Phase->Patterns[Index].bCanStartDuringApproach) continue;
		// Queries may invoke authored callbacks. Copy the entry and reject a changed phase afterwards.
		const FRPGBossPatternDefinition Entry = Phase->Patterns[Index];
		FGameplayAbilitySpecHandle Candidate;
		const bool bEligible = Query(Entry, Revision, Candidate);
		if (!IsCurrent(Revision)) { OutPatternId = {}; return {}; }
		if (!bEligible) continue;
		const bool bWeighted = Mode == ERPGBossPatternSelection::Weighted;
		if (!bWeighted && Mode != ERPGBossPatternSelection::Random)
		{
			Selected = Candidate; OutPatternId = Entry.PatternId;
			break;
		}
		// Prefer alternate, spaced patterns. Never stall if only a repeat passes GAS.
		const double* Last = LastCompletion.Find(Entry.PatternId);
		const int32 Tier = !bWeighted ? 0 : (Entry.PatternId == LastPattern ? 0 :
			(Last && Now - *Last < Entry.RepeatDelaySeconds ? 1 : 2));
		if (Tier < BestTier) continue;
		if (Tier > BestTier) { BestTier = Tier; TotalWeight = 0.; }
		const double Weight = bWeighted ? Entry.Weight : 1.;
		TotalWeight += Weight;
		if (TotalWeight == Weight || FMath::FRand() * TotalWeight < Weight)
		{
			Selected = Candidate; OutPatternId = Entry.PatternId;
		}
	}
	if (Selected.IsValid())
		UE_LOG(LogBossPatterns, Verbose, TEXT("Selected %s mode=%d approach=%d tier=%d"),
			*OutPatternId.ToString(), static_cast<int32>(Mode), bApproaching, BestTier);
	return Selected;
}
bool URPGBossPatternExecutor::CanActivate(FGameplayTag PatternId, int32 ExpectedRevision)
{
	const FRPGBossPatternDefinition* Entry = Find(PatternId);
	FGameplayAbilitySpecHandle Handle;
	return Entry && Query(*Entry, ExpectedRevision, Handle);
}
bool URPGBossPatternExecutor::TryActivate(FGameplayTag PatternId, int32 ExpectedRevision, uint64* OutRun)
{
	if (OutRun) *OutRun = 0;
	const FRPGBossPatternDefinition* Found = Find(PatternId);
	if (!Found || !IsCurrent(ExpectedRevision) || RunSerial == MAX_uint64) return false;
	const FRPGBossPatternDefinition Entry = *Found;
	FGameplayAbilitySpecHandle Handle;
	if (!Query(Entry, ExpectedRevision, Handle)) return false;
	URPGBossAIComponent* Boss = GetBoss();
	const FRPGBossPhaseDefinition* Phase = Boss->GetActivePhaseDefinition();
	const int32 Index = Phase->Patterns.IndexOfByPredicate([PatternId](const auto& Item) { return Item.PatternId == PatternId; });
	if (Index != INDEX_NONE && (Phase->bSuspendCombatAI ||
		(Phase->PatternSelection == ERPGBossPatternSelection::Sequence && Index != NextSequenceIndex))) return false;
	++RunSerial;
	if (OutRun) *OutRun = RunSerial;
	Result = ERPGBossPatternResult::Running;
	ActivePattern = Entry;
	StepIndex = 0;
	bFrameLocked = false;
	ActiveEncounter = Boss->GetBossState().EncounterId; ActivePhase = Boss->GetBossState().PhaseIndex;
	ActiveSequenceIndex = Phase->PatternSelection == ERPGBossPatternSelection::Sequence ? Index : INDEX_NONE;
	if (Launch(Entry, Handle, ExpectedRevision)) return true;
	Complete(false, TEXT("StartRejected"));
	return false;
}

bool URPGBossPatternExecutor::Launch(const FRPGBossPatternDefinition& Entry, FGameplayAbilitySpecHandle Handle, int32 Revision)
{
	UAbilitySystemComponent* ASC = GetASC();
	const FGameplayAbilitySpec* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
	URPGBossGameplayAbility* Ability = Spec ? Cast<URPGBossGameplayAbility>(Spec->GetPrimaryInstance()) : nullptr;
	if (!Ability || Spec->IsActive() || Ability->GetBossExecutionSerial() == MAX_uint64) return false;
	TGuardValue<bool> LaunchGuard(bLaunching, true);
	Pending = Entry; PendingHandle = Handle; PendingRevision = Revision; bConsumed = false;
	ActiveASC = ASC; ActiveAbility = Ability; ActiveHandle = Handle;
	ActiveSerial = Ability->GetBossExecutionSerial() + 1;
	EndedDelegate = ASC->OnAbilityEnded.AddUObject(this, &ThisClass::OnAbilityEnded);
	UE_LOG(LogBossPatterns, Verbose, TEXT("Start encounter=%d phase=%d run=%llu id=%s step=%d ability=%s"),
		ActiveEncounter, ActivePhase, RunSerial, *Entry.PatternId.ToString(), StepIndex, *GetNameSafe(Entry.AbilityClass.Get()));
	const bool bActivated = ASC->TryActivateAbility(Handle, false);
	Pending = {}; PendingHandle = {}; PendingRevision = INDEX_NONE;
	return bActivated && bConsumed;
}
bool URPGBossPatternExecutor::CaptureExecution(FGameplayAbilitySpecHandle Handle, URPGBossGameplayAbility* Ability,
	FRPGBossPatternExecution& Out)
{
	Out = {};
	URPGBossAIComponent* Boss = GetBoss();
	const FRPGBossPhaseDefinition* Phase = Boss ? Boss->GetActivePhaseDefinition() : nullptr;
	if (!Phase || !Ability) return false;
	Out.bShowTelegraph = Boss->ShouldShowTelegraphsByDefault();
	if (bLaunching && Result == ERPGBossPatternResult::Running && !bConsumed && PendingHandle == Handle && ActiveAbility == Ability &&
		Ability->GetBossExecutionSerial() == ActiveSerial && IsCurrent(PendingRevision))
	{
		bConsumed = true;
		Out.PatternId = Pending.PatternId;
		Out.bFixedChain = !ActivePattern.FollowUpStrikes.IsEmpty();
		Out.bContinuation = StepIndex > 0;
		if (Out.bContinuation) Out.AttackFrame = AttackFrame;
		Out.bShowTelegraph = Pending.ShouldShowTelegraph(Out.bShowTelegraph);
		Out.Settings = Pending.Settings ? DuplicateObject<URPGBossPatternSettings>(Pending.Settings, Ability) : nullptr;
		return true;
	}
	// Class-only/direct GAS callers cannot bypass the identity/policy of an entry-based attack.
	return Phase->Patterns.IsEmpty() && Phase->PhaseEntryPattern.AbilityClass != Ability->GetClass();
}
bool URPGBossPatternExecutor::CommitFrame(const URPGBossGameplayAbility* Ability, const FTransform& Frame)
{
	if (!bLaunching || !bConsumed || bFrameLocked || StepIndex != 0 || !Ability || ActiveAbility.Get() != Ability ||
		ActiveSerial != Ability->GetBossExecutionSerial() || ActivePattern.FollowUpStrikes.IsEmpty() || Frame.ContainsNaN())
		return false;
	AttackFrame = Frame;
	bFrameLocked = true;
	return true;
}

void URPGBossPatternExecutor::OnAbilityEnded(const FAbilityEndedData& Data)
{
	if (Data.AbilitySpecHandle != ActiveHandle || Data.AbilityThatEnded != ActiveAbility.Get() ||
		!ActiveAbility.IsValid() || ActiveAbility->GetBossExecutionSerial() != ActiveSerial) return;
	DetachStep();
	const URPGBossAIComponent* Boss = GetBoss();
	if (Data.bWasCancelled || !bConsumed || !Boss || !Boss->GetActivePhaseDefinition() ||
		Boss->GetBossState().EncounterId != ActiveEncounter || Boss->GetBossState().PhaseIndex != ActivePhase)
	{
		Complete(false, TEXT("Interrupted"));
		return;
	}
	if (!ActivePattern.FollowUpStrikes.IsValidIndex(StepIndex))
	{
		Complete(true, TEXT("Finished"));
		return;
	}
	// GAS is still notifying end observers. A new grant/activation must wait until the stack unwinds.
	if (!bFrameLocked) { Complete(false, TEXT("MissingFrame")); return; }
	++StepIndex;
	ContinuationTimer = Boss->GetWorld()->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &ThisClass::Continue, RunSerial));
}

void URPGBossPatternExecutor::Continue(uint64 Run)
{
	if (Run != RunSerial || Result != ERPGBossPatternResult::Running) return;
	const auto* Boss = GetBoss();
	if (!Boss || !ActivePattern.FollowUpStrikes.IsValidIndex(StepIndex - 1) ||
		Boss->GetBossState().EncounterId != ActiveEncounter || Boss->GetBossState().PhaseIndex != ActivePhase)
	{
		Complete(false, TEXT("StaleStep"));
		return;
	}
	const int32 Revision = Boss->GetBossState().Revision;
	FRPGBossPatternDefinition Step = ActivePattern;
	Step.AbilityClass = ActivePattern.FollowUpStrikes[StepIndex - 1].Get();
	FGameplayAbilitySpecHandle Handle;
	if (!Query(Step, Revision, Handle, true) || !Launch(Step, Handle, Revision)) Complete(false, TEXT("StepRejected"));
}

void URPGBossPatternExecutor::DetachStep()
{
	if (ActiveASC.IsValid()) ActiveASC->OnAbilityEnded.Remove(EndedDelegate);
	EndedDelegate.Reset(); ActiveASC.Reset(); ActiveAbility.Reset(); ActiveHandle = {};
}

void URPGBossPatternExecutor::Complete(bool bSuccess, const TCHAR* Reason)
{
	if (Result != ERPGBossPatternResult::Running) return;
	const auto* Boss = GetBoss();
	const FRPGBossPhaseDefinition* Phase = Boss ? Boss->GetActivePhaseDefinition() : nullptr;
	if (Boss && Boss->GetWorld()) Boss->GetWorld()->GetTimerManager().ClearTimer(ContinuationTimer);
	if (bSuccess && Phase)
	{
		if (Phase->Patterns.IsValidIndex(ActiveSequenceIndex))
			NextSequenceIndex = (ActiveSequenceIndex + 1) % Phase->Patterns.Num();
		LastPattern = ActivePattern.PatternId;
		LastCompletion.Add(LastPattern, Boss->GetWorld()->GetTimeSeconds());
	}
	UE_LOG(LogBossPatterns, Verbose, TEXT("End encounter=%d phase=%d run=%llu id=%s step=%d reason=%s"),
		ActiveEncounter, ActivePhase, RunSerial, *ActivePattern.PatternId.ToString(), StepIndex, Reason);
	Result = bSuccess ? ERPGBossPatternResult::Succeeded : ERPGBossPatternResult::Failed;
	DetachStep();
	ActivePattern = {};
	bFrameLocked = false;
}

ERPGBossPatternResult URPGBossPatternExecutor::GetResult(uint64 Run) const
{
	if (!Run || Run != RunSerial) return ERPGBossPatternResult::Failed;
	if (Result == ERPGBossPatternResult::Running && ActiveHandle.IsValid() &&
		(!ActiveAbility.IsValid() || !ActiveAbility->IsActive() || ActiveAbility->GetBossExecutionSerial() != ActiveSerial ||
		 !ActiveAbility->IsBossExecutionValid())) return ERPGBossPatternResult::Failed;
	return Result;
}

void URPGBossPatternExecutor::Cancel(uint64 Run)
{
	if (Run != RunSerial || Result != ERPGBossPatternResult::Running) return;
	UAbilitySystemComponent* ASC = ActiveASC.Get();
	const FGameplayAbilitySpecHandle Handle = ActiveHandle;
	const bool bOwned = ASC && ASC->IsOwnerActorAuthoritative() && ActiveAbility.IsValid() &&
		ActiveAbility->IsActive() && ActiveAbility->GetBossExecutionSerial() == ActiveSerial;
	Complete(false, TEXT("Cancelled"));
	if (bOwned) ASC->CancelAbilityHandle(Handle);
}

void URPGBossPatternExecutor::Reset()
{
	// Cancellation broadcasts to GAS observers synchronously. Keep them out of selection until reset is complete.
	TGuardValue<bool> ResetGuard(bQuerying, true);
	Cancel(RunSerial);
	Result = ERPGBossPatternResult::Failed;
	PreparedId = {}; PreparedTarget.Reset();
	LastCompletion.Reset(); LastPattern = {};
	Pending = {}; PendingHandle = {}; PendingRevision = INDEX_NONE;
	NextSequenceIndex = 0; ActiveSequenceIndex = INDEX_NONE;
}
