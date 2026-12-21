#pragma once

#include "Skill/RPGGameplayAbility_SkillContainer.h"
#include "Animation/AnimInstance.h"
#include "RPGEquippedClassSkillAbility.generated.h"

class ARPGPlayerWeapon;

/** Class-granted skill. Capture the weapon and montage instance for the committed cast. */
UCLASS(Abstract)
class PROJECT_RPG_API URPGEquippedClassSkillAbility : public URPGGameplayAbility_SkillContainer
{
	GENERATED_BODY()

public:
	URPGEquippedClassSkillAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override;
	virtual bool PlaySkillMontage(FName StartSection) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled) override;

protected:
	APawn* GetClassCaster() const;
	ARPGPlayerWeapon* GetCastWeapon() const;
	FGameplayTag GetCastSkillTag() const;
	bool IsClassCastCurrent() const;
	float GetClassMontagePosition() const;
	bool ApplyClassStrike(const FHitResult& Hit, float Damage);

	virtual bool CanStartClassSkill(const FGameplayAbilityActorInfo& Info, ARPGPlayerWeapon& Weapon,
		UAnimMontage& Montage) const { return false; }
	virtual void OnClassMontageStarted() {}
	virtual void OnClassMontageNotify(FName NotifyName) {}
	virtual void OnClassMontageEnding() {}

private:
	friend class ARPGElementSpell;
	void ConfirmIceSpearRescue(APawn* Source, APawn* Target, uint64 Serial, const struct FRPGApprovedHitContext& Lifetime,
		class URPGCombatContributionComponent* Receiver, uint32 Generation);
	// Only the authored notify or the verified spell actor supplies hits.
	virtual void HandleApplyDamage(const FGameplayEventData&) override final {}
	virtual void HandleApplyAOEDamage(const FGameplayEventData&) override final {}
	UFUNCTION()
	void HandleClassNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload);
	TWeakObjectPtr<ARPGPlayerWeapon> CastWeapon;
	TWeakObjectPtr<UAnimInstance> CastAnim;
	int32 MontageInstanceId = INDEX_NONE;
	bool bStartedClassMontage = false;
};
