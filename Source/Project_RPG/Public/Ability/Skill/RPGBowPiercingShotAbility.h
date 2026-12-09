#pragma once

#include "Animation/AnimInstance.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "RPGBowPiercingShotAbility.generated.h"

class ARPGPlayerWeapon;
class ARPGBowPiercingArrowProjectile;

/** Class-owned single fantasy shot with one game hit per distinct target. */
UCLASS()
class PROJECT_RPG_API URPGBowPiercingShotAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()
public:
	URPGBowPiercingShotAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual bool PlaySkillMontage(FName StartSection) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

private:
	friend class ARPGBowPiercingArrowProjectile;
	static ARPGPlayerWeapon* ResolveBow(const FGameplayAbilityActorInfo* Info);
	bool HasCurrentCast() const;

	UFUNCTION()
	void HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	bool CanContinuePiercing(const ARPGBowPiercingArrowProjectile& Projectile, uint64 Serial) const;
	bool ApplyPiercingHit(ARPGBowPiercingArrowProjectile& Projectile, uint64 Serial,
		APawn* Target, const FHitResult& Hit);

	// This skill never consumes the generic legacy hit/AOE event route.
	virtual void HandleApplyDamage(const FGameplayEventData&) override {}
	virtual void HandleApplyAOEDamage(const FGameplayEventData&) override {}

	TWeakObjectPtr<ARPGPlayerWeapon> CastBow;
	TWeakObjectPtr<UAnimInstance> ReleaseAnim;
	TWeakObjectPtr<ARPGBowPiercingArrowProjectile> ActiveArrow;
	TSet<TWeakObjectPtr<APawn>> ContactedTargets;
	int32 ReleaseMontageInstanceId = INDEX_NONE;
	bool bReleaseConsumed = false;
};
