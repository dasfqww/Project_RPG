#pragma once

#include "Ability/RPGPlayerGameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "RPGSpearThrustAbility.generated.h"

UCLASS()
class PROJECT_RPG_API URPGSpearThrustAbility final : public URPGPlayerGameplayAbility
{
	GENERATED_BODY()

public:
	URPGSpearThrustAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* RelevantTags) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

private:
	UFUNCTION()
	void HandleThrust(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	TWeakObjectPtr<UAnimInstance> ActiveAnim;
	TWeakObjectPtr<UAnimMontage> ThrustMontage;
	int32 InstanceId = INDEX_NONE;
};
