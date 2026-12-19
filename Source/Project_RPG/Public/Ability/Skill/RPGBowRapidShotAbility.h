#pragma once

#include "Animation/AnimInstance.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "RPGBowRapidShotAbility.generated.h"

class ARPGPlayerWeapon;
class ARPGBowRapidArrowProjectile;

/** Class-owned mobile burst. Each distinct authored montage release is consumed
 * once by the server; all projectiles belong to the same committed skill cast. */
UCLASS()
class PROJECT_RPG_API URPGBowRapidShotAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()
public:
	URPGBowRapidShotAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual bool PlaySkillMontage(FName StartSection) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

	bool DidFireAllShots() const;

private:
	uint8 FiredShots = 0;
	friend class ARPGBowRapidArrowProjectile;
	static ARPGPlayerWeapon* ResolveBow(const FGameplayAbilityActorInfo* Info);
	bool HasCurrentCast() const;

	UFUNCTION()
	void HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	bool ApplyRapidHit(ARPGBowRapidArrowProjectile& Projectile, uint64 Serial,
		APawn* Target, const FHitResult& Hit);

	// This skill never consumes the generic legacy hit/AOE event route.
	virtual void HandleApplyDamage(const FGameplayEventData&) override {}
	virtual void HandleApplyAOEDamage(const FGameplayEventData&) override {}

	TWeakObjectPtr<ARPGPlayerWeapon> CastBow;
	TWeakObjectPtr<UAnimInstance> ReleaseAnim;
	TSet<TWeakObjectPtr<ARPGBowRapidArrowProjectile>> ActiveArrows;
	int32 ReleaseMontageInstanceId = INDEX_NONE;
	uint8 ConsumedReleaseMask = 0;
};
