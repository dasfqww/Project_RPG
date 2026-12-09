#pragma once

#include "Animation/AnimInstance.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "RPGBowSnareTrapAbility.generated.h"

class ARPGPlayerWeapon;
class ARPGBowSnareTrap;

/** Class-owned ground rune placement. The server commits a single rune at the authored cue. */
UCLASS()
class PROJECT_RPG_API URPGBowSnareTrapAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()
public:
	URPGBowSnareTrapAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual bool PlaySkillMontage(FName StartSection) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

private:
	static ARPGPlayerWeapon* ResolveBow(const FGameplayAbilityActorInfo* Info);
	bool HasCurrentCast() const;

	UFUNCTION()
	void HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload);

	// This skill never consumes the generic legacy hit/AOE event route.
	virtual void HandleApplyDamage(const FGameplayEventData&) override {}
	virtual void HandleApplyAOEDamage(const FGameplayEventData&) override {}

	TWeakObjectPtr<ARPGPlayerWeapon> CastBow;
	TWeakObjectPtr<UAnimInstance> ReleaseAnim;
	TWeakObjectPtr<ARPGBowSnareTrap> LastTrap;
	TWeakObjectPtr<ARPGBowSnareTrap> PlacedThisCast;
	int32 ReleaseMontageInstanceId = INDEX_NONE;
	bool bReleaseConsumed = false;
};
