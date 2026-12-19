#pragma once

#include "Ability/RPGGameplayAbility.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Animation/AnimInstance.h"
#include "RPGBowBasicShotAbility.generated.h"

class ARPGPlayerWeapon;
class UAnimMontage;

/** Weapon-granted single shot, with predicted presentation and an authoritative release. */
UCLASS()
class PROJECT_RPG_API URPGBowBasicShotAbility final : public URPGGameplayAbility, public IRPGWeaponMontageSource
{
	GENERATED_BODY()

public:
	URPGBowBasicShotAbility();

	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* Info, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

	virtual FSoftObjectPath GetWeaponMontagePath() const override;
	static UAnimMontage* ResolveLocalMontage();

	bool DidFire() const { return bFired; }

private:
	bool bFired = false;
	static ARPGPlayerWeapon* ResolveWeapon(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info);
	UFUNCTION()
	void HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	UFUNCTION()
	void HandleCompleted();
	UFUNCTION()
	void HandleInterrupted();

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;
	UPROPERTY()
	TSubclassOf<UGameplayEffect> DamageEffectClass;
	TWeakObjectPtr<UAnimInstance> ReleaseAnim;
	int32 MontageInstanceId = INDEX_NONE;
	bool bReleaseConsumed = false;
};
