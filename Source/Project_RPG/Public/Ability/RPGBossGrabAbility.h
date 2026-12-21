#pragma once

#include "Ability/RPGBossGameplayAbility.h"
#include "Combat/RPGCombatContributionTypes.h"
#include "RPGBossGrabAbility.generated.h"

class URPGBossGrabHold;
class URPGCombatContributionComponent;
class UAnimMontage;
enum class EVisibilityBasedAnimTickOption : uint8;

/** Telegraph and catch share one frozen server query. Only the captured pawn can receive the slam. */
UCLASS()
class PROJECT_RPG_API URPGBossGrabAbility : public URPGBossGameplayAbility
{
	GENERATED_BODY()
public:
	URPGBossGrabAbility();
	/** Live server-side rescue only. Callers must pin the meter generation across damage callbacks. */
	static URPGCombatContributionComponent* FindRescueMeter(APawn* Rescuer, APawn* Target);
	static constexpr float RescueStagger = 20.f;
protected:
	virtual bool RequiresExecutionTarget() const override { return false; }
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
	UPROPERTY(EditDefaultsOnly, Category="Grab") TObjectPtr<UAnimMontage> ReachMontage;
	UPROPERTY(EditDefaultsOnly, Category="Grab", meta=(ClampMin="0.1")) float ReachTime = 1.f;
	EVisibilityBasedAnimTickOption SavedAnimTickOption{};
	bool bOwnsAnimTick = false;
	bool bSlamming = false;
	UPROPERTY() TSubclassOf<UGameplayEffect> SlamEffect;
	FRPGHitQueryContext CatchQuery;
	FTimerHandle Timer;
	TWeakObjectPtr<URPGBossGrabHold> Hold;
	TWeakObjectPtr<AController> VictimController;
	TWeakObjectPtr<URPGCombatContributionComponent> Meter;
	FRPGCombatContributionReceiverProfile PreviousProfile;
	uint32 HoldSequence = 0;
	uint32 MeterGeneration = 0;
	int32 TelegraphSequence = 0;
	bool bRescued = false;
	void Catch(uint64 Serial);
	void CheckHold(uint64 Serial);
	void Slam(APawn& Victim);
	void Finish(bool bCancelled);
	UFUNCTION() void OnContribution(FRPGCombatContributionState State);
};

