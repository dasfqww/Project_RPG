#pragma once

#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "RPGGreatSwordCounterAbility.generated.h"

/** A committed guard montage can intercept frontal, blockable NPC weapon hits. */
UCLASS()
class PROJECT_RPG_API URPGGreatSwordCounterAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()

public:
	virtual bool TryInterceptWeaponHit(APawn& Attacker, APawn& Defender) override;

protected:
	virtual void InputPressed(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void HandleApplyAOEDamage(const FGameplayEventData& Payload) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	enum class EGuardStage : uint8
	{
		FirstGuard,
		FirstParry,
		WaitingForSecondInput,
		SecondGuard,
		SecondParry,
		Spent
	};

	void OnSecondInputTimedOut();

	TWeakObjectPtr<APawn> CounterTarget;
	FTimerHandle SecondInputTimeout;
	EGuardStage GuardStage = EGuardStage::FirstGuard;
	float GuardPlayRate = 1.f;
	bool bGuardInputReleased = false;
};
