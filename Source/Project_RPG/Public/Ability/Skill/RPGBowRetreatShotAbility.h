#pragma once

#include "Animation/AnimInstance.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "RPGBowRetreatShotAbility.generated.h"

class ARPGPlayerWeapon;
class ARPGBowRetreatArrowProjectile;

/** Class-owned instant skill. Its authored full-body montage provides the retreat;
 * only the matching authoritative montage release may launch a game projectile. */
UCLASS()
class PROJECT_RPG_API URPGBowRetreatShotAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()
public:
	URPGBowRetreatShotAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual bool PlaySkillMontage(FName StartSection) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

private:
	friend class ARPGBowRetreatArrowProjectile;
	static ARPGPlayerWeapon* ResolveBow(const FGameplayAbilityActorInfo* Info);
	bool HasCurrentCast() const;

	UFUNCTION()
	void HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	bool ApplyRetreatHit(const ARPGBowRetreatArrowProjectile& Projectile, uint64 Serial,
		APawn* Target, const FHitResult& Hit);

	// This skill never consumes the generic legacy hit/AOE event route.
	virtual void HandleApplyDamage(const FGameplayEventData&) override {}
	virtual void HandleApplyAOEDamage(const FGameplayEventData&) override {}

	TWeakObjectPtr<ARPGPlayerWeapon> CastBow;
	TWeakObjectPtr<UAnimInstance> ReleaseAnim;
	TWeakObjectPtr<ARPGBowRetreatArrowProjectile> ActiveArrow;
	int32 ReleaseMontageInstanceId = INDEX_NONE;
	bool bReleaseConsumed = false;
};
