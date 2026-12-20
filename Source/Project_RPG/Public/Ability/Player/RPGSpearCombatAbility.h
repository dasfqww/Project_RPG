#pragma once

#include "Ability/RPGPlayerGameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "RPGSpearCombatAbility.generated.h"

class ARPGSpearShieldWeapon;

/** Weapon-granted actions share the same montage lifetime, equipment proof and server hit path. */
UCLASS(Abstract)
class PROJECT_RPG_API URPGSpearCombatAbility : public URPGPlayerGameplayAbility, public IRPGWeaponMontageSource
{
	GENERATED_BODY()

public:
	URPGSpearCombatAbility();
	virtual FSoftObjectPath GetWeaponMontagePath() const override { return PathForPackage(MontagePackage); }
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* RelevantTags) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;
	virtual bool TryInterceptWeaponHit(APawn& Attacker, APawn& Defender) override;
	bool TryInterceptImpact(APawn& Attacker, APawn& Defender, const AActor& Threat);

protected:
	virtual float GetRPGCooldownDuration(FGameplayAbilitySpecHandle, const FGameplayAbilityActorInfo*) const override
	{
		return CooldownSeconds;
	}
	virtual bool BlockImpact(UAbilitySystemComponent& ASC, float Position) { return false; }
	virtual bool CanStart(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage) const { return true; }

	FString MontagePackage;
	float DamageScale = 1.f;
	float CooldownSeconds = 1.f;
	int32 Strikes = 1;
	bool bTimedDefense = false;
	bool bHoldGuard = false;
	bool bCountered = false;

private:
	UAnimMontage* ResolveMontage() const;
	ARPGSpearShieldWeapon* CurrentServerWeapon(APawn* Pawn) const;
	UFUNCTION()
	void HandleStrike(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	UFUNCTION()
	void ReleaseGuard(float HeldSeconds);
	TWeakObjectPtr<UAnimInstance> ActiveAnim;
	TWeakObjectPtr<UAnimMontage> ActiveMontage;
	TWeakObjectPtr<ARPGSpearShieldWeapon> ActiveSpear;
	int32 InstanceId = INDEX_NONE;
	int32 StrikesConsumed = 0;
};

UCLASS()
class PROJECT_RPG_API URPGSpearGuardAbility final : public URPGSpearCombatAbility
{
	GENERATED_BODY()
public:
	URPGSpearGuardAbility();
private:
	virtual bool CanStart(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage) const override;
	virtual bool BlockImpact(UAbilitySystemComponent& ASC, float Position) override;
};

UCLASS()
class PROJECT_RPG_API URPGSpearCounterAbility final : public URPGSpearCombatAbility
{
	GENERATED_BODY()
public:
	URPGSpearCounterAbility();
private:
	virtual bool BlockImpact(UAbilitySystemComponent& ASC, float Position) override;
};
