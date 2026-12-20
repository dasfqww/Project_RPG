#pragma once

#include "Ability/RPGPlayerGameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Item/RPGElementSpell.h"
#include "RPGElementSpellAbility.generated.h"

/** Weapon-granted staff spells share the predicted montage and a single authoritative release. */
UCLASS(Abstract)
class PROJECT_RPG_API URPGElementSpellAbility : public URPGPlayerGameplayAbility, public IRPGWeaponMontageSource
{
	GENERATED_BODY()
public:
	URPGElementSpellAbility();
	virtual FSoftObjectPath GetWeaponMontagePath() const override { return PathForPackage(MontagePackage); }
	UAnimMontage* ResolveLocalMontage() const;
	static const URPGElementSpellAbility* ForSkill(FGameplayTag Tag);
	FName GetReleaseName() const { return ReleaseName; }
	void ReleaseSpell(APawn& Source, const FRPGElementCast& CastAtRelease, APawn* Candidate,
		const FGameplayEffectSpecHandle& Damage) const;
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;
protected:
	void Configure(ERPGElementSpell Kind, FGameplayTag Tag, const FString& SpellId, float DurationSeconds, float DamageFactor);

private:
	virtual float GetRPGCooldownDuration(FGameplayAbilitySpecHandle, const FGameplayAbilityActorInfo*) const override
	{
		return CooldownSeconds;
	}
	void BindGroundTarget(const FGameplayAbilityActorInfo& Info);
	void ReceiveGroundTarget(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag);
	static bool ResolveGround(APawn& Source, const FRPGElementCast& CastAtRelease, APawn* Candidate, FVector& Location);
	UFUNCTION()
	void HandleRelease(FName CueName, const FBranchingPointNotifyPayload& Payload);

	ERPGElementSpell Spell = ERPGElementSpell::FrostWave;
	float CooldownSeconds = 0.f;
	float DamageScale = 0.f;
	FString MontagePackage;
	FName ReleaseName;
	TWeakObjectPtr<UAnimInstance> ActiveAnim;
	TWeakObjectPtr<UAnimMontage> ActiveMontage;
	int32 InstanceId = INDEX_NONE;
	bool bReleased = false;
	FRPGElementCast Origin;
	FDelegateHandle LockDelegate;
	TWeakObjectPtr<APawn> LockHint;
};

UCLASS()
class PROJECT_RPG_API URPGFrostWaveAbility final : public URPGElementSpellAbility
{
	GENERATED_BODY()
public:
	URPGFrostWaveAbility();
};

UCLASS()
class PROJECT_RPG_API URPGFireZoneAbility final : public URPGElementSpellAbility
{
	GENERATED_BODY()
public:
	URPGFireZoneAbility();
};

UCLASS()
class PROJECT_RPG_API URPGIceSpearAbility final : public URPGElementSpellAbility
{
	GENERATED_BODY()
public:
	URPGIceSpearAbility();
};
