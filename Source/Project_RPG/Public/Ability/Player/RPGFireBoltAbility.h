#pragma once

#include "Ability/RPGGameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "RPGFireBoltAbility.generated.h"

class ARPGPlayerWeapon;
class UAnimMontage;

/** The staff grants a predicted spell montage. Its release belongs to the server. */
UCLASS()
class PROJECT_RPG_API URPGFireBoltAbility final : public URPGGameplayAbility, public IRPGWeaponMontageSource
{
	GENERATED_BODY()

public:
	URPGFireBoltAbility();
	virtual FSoftObjectPath GetWeaponMontagePath() const override { return PathForPackage(TEXT("/Game/LocalRPGAnimations/Elementalist/Attack/AM_FireBolt")); }

	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* Info, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

	static UAnimMontage* ResolveLocalMontage();

	/** The basic staff grant owns one server-only chain across the four spells. */
	static bool AdvanceFusion(APawn& Source, ARPGPlayerWeapon& Weapon, bool bFire);

private:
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
	bool bFired = false;
	FRPGApprovedHitContext ChainLifetime;
	TWeakObjectPtr<AController> ChainController;
	double ChainDeadline = 0.;
	bool bLastWasFire = false;
	bool bFusionReady = false;
};
