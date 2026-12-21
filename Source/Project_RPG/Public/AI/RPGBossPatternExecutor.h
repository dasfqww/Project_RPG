#pragma once

#include "AI/RPGBossPatternDefinition.h"
#include "GameplayAbilitySpecHandle.h"
#include "TimerManager.h"
#include "RPGBossPatternExecutor.generated.h"

class UAbilitySystemComponent;
class APawn;
class URPGBossAIComponent;
struct FAbilityEndedData;
enum class ERPGBossPatternResult : uint8 { Running, Succeeded, Failed };

/** Server-only pattern orchestration, owned by BossAI. GAS owns execution/costs/cooldowns. */
UCLASS()
class PROJECT_RPG_API URPGBossPatternExecutor : public UObject
{
	GENERATED_BODY()
public:
	FGameplayAbilitySpecHandle Select(FGameplayTag& OutPatternId);
	bool PrepareApproach(APawn* Target);
	bool CanActivate(FGameplayTag PatternId, int32 ExpectedRevision);
	bool TryActivate(FGameplayTag PatternId, int32 ExpectedRevision, uint64* OutRun = nullptr);
	ERPGBossPatternResult GetResult(uint64 Run) const;
	void Cancel(uint64 Run);
	bool IsPendingContinuation(FGameplayAbilitySpecHandle Handle) const;
	bool CommitFrame(const URPGBossGameplayAbility* Ability, const FTransform& Frame);
	bool CaptureExecution(FGameplayAbilitySpecHandle Handle, URPGBossGameplayAbility* Ability, FRPGBossPatternExecution& Out);
	const URPGBossPatternSettings* GetPendingSettings(FGameplayAbilitySpecHandle Handle) const;
	void Reset();

private:
	URPGBossAIComponent* GetBoss() const;
	UAbilitySystemComponent* GetASC() const;
	bool IsCurrent(int32 Revision) const;
	const FRPGBossPatternDefinition* Find(FGameplayTag PatternId) const;
	bool Query(const FRPGBossPatternDefinition& Entry, int32 Revision, FGameplayAbilitySpecHandle& OutHandle, bool bContinuation = false);
	FGameplayAbilitySpecHandle Choose(FGameplayTag& OutPatternId, bool bApproaching);
	bool Launch(const FRPGBossPatternDefinition& Entry, FGameplayAbilitySpecHandle Handle, int32 Revision);
	void Continue(uint64 Run);
	void DetachStep();
	void Complete(bool bSuccess, const TCHAR* Reason);
	void OnAbilityEnded(const FAbilityEndedData& Data);

	FGameplayTag PreparedId;
	TWeakObjectPtr<APawn> PreparedTarget;
	TMap<FGameplayTag, double> LastCompletion;
	FGameplayTag LastPattern;
	uint64 RunSerial = 0;
	ERPGBossPatternResult Result = ERPGBossPatternResult::Failed;
	UPROPERTY(Transient) FRPGBossPatternDefinition ActivePattern;
	int32 StepIndex = 0;
	FTransform AttackFrame = FTransform::Identity;
	bool bFrameLocked = false;
	FTimerHandle ContinuationTimer;
	UPROPERTY(Transient) FRPGBossPatternDefinition Pending;
	FGameplayAbilitySpecHandle PendingHandle;
	int32 PendingRevision = INDEX_NONE;
	bool bQuerying = false;
	bool bLaunching = false;
	bool bConsumed = false;
	TWeakObjectPtr<UAbilitySystemComponent> ActiveASC;
	TWeakObjectPtr<URPGBossGameplayAbility> ActiveAbility;
	FGameplayAbilitySpecHandle ActiveHandle;
	FDelegateHandle EndedDelegate;
	uint64 ActiveSerial = 0;
	int32 ActiveEncounter = 0;
	int32 ActivePhase = INDEX_NONE;
	int32 ActiveSequenceIndex = INDEX_NONE;
	int32 NextSequenceIndex = 0;
};
