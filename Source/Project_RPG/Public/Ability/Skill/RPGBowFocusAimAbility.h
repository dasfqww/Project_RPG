#pragma once

#include "Ability/RPGGameplayAbility.h"
#include "GameplayEffect.h"
#include "PlayerClass/RPGClassIdentityStats.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "RPGBowFocusAimAbility.generated.h"

class ARPGPlayerWeapon;
struct FRPGSkillAssetLease;

UCLASS(NotBlueprintable)
class URPGBowFocusStateEffect final : public UGameplayEffect
{
	GENERATED_BODY()
public:
	URPGBowFocusStateEffect();
};

/** Server-owned stance. The class skill policy consumes it once at precision-shot commit. */
UCLASS(NotBlueprintable)
class PROJECT_RPG_API URPGBowFocusAimAbility final : public URPGGameplayAbility,
	public IRPGClassSkillPolicy, public IRPGClassIdentityStats
{
	GENERATED_BODY()
public:
	URPGBowFocusAimAbility();
	virtual void ReadIdentityStats(const UAbilitySystemComponent& ASC, FText& Title,
		TArray<FRPGIdentityStatRow>& Rows) const override;
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* Relevant = nullptr) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;
	virtual bool CanCommitClassSkill(const URPGGameplayAbility_SkillContainer&) const override { return true; }
	virtual bool CommitClassSkill(URPGGameplayAbility_SkillContainer& Skill, float& DamageMultiplier,
		bool& bSuppressGain) const override;
	virtual void OnClassSkillHitConfirmed(URPGGameplayAbility_SkillContainer&) const override {}

private:
	virtual void OnGiveAbility(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec) override;
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec) override;
	virtual void OnRemoveAbility(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec) override;
	void OnOwnerAimChanged(FGameplayTag Tag, int32 NewCount);
	void UnbindOwnerPose();
	virtual void OnCombatContextChanged(AActor& Avatar, UAbilitySystemComponent& ASC, ERPGClassCombatChange Change) override;
	bool HasCurrentAim() const;
	bool GrantMarker(FGameplayTag Tag, FActiveGameplayEffectHandle& Destination);
	void UpdateFocus();
	void Finish(bool bCancelled);
	void OnAnotherAbilityStarted(UGameplayAbility* Ability);

	TSharedPtr<FRPGSkillAssetLease> FocusPoseLease;
	TWeakObjectPtr<ARPGPlayerWeapon> FocusBow;
	TWeakObjectPtr<UAnimMontage> FocusMontage;
	TWeakObjectPtr<UAbilitySystemComponent> OwnerPoseASC;
	TWeakObjectPtr<UAnimInstance> OwnerPoseAnim;
	TWeakObjectPtr<UAnimMontage> OwnerPoseMontage;
	FDelegateHandle OwnerPoseChanged;
	FVector StartLocation = FVector::ZeroVector;
	double ReadyAt = 0.0;
	FTimerHandle UpdateTimer;
	FDelegateHandle AbilityStarted;
	FActiveGameplayEffectHandle AimingEffect, ReadyEffect;
	bool bClosing = false;
};
