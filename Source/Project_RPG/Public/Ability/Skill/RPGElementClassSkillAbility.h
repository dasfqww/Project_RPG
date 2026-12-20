#pragma once

#include "Ability/Skill/RPGEquippedClassSkillAbility.h"
#include "Item/RPGElementSpell.h"
#include "RPGElementClassSkillAbility.generated.h"

/** Learned staff spells use the class skill's commit, cooldown and slot checks. */
UCLASS(Blueprintable)
class PROJECT_RPG_API URPGElementClassSkillAbility : public URPGEquippedClassSkillAbility
{
	GENERATED_BODY()

protected:
	virtual bool CanStartClassSkill(const FGameplayAbilityActorInfo& Info, ARPGPlayerWeapon& Weapon,
		UAnimMontage& Montage) const override;
	virtual void OnClassMontageStarted() override;
	virtual void OnClassMontageNotify(FName NotifyName) override;
	virtual void OnClassMontageEnding() override;

private:
	FRPGElementCast Origin;
	bool bReleased = false;
};

/** Server-owned passive grant. The current staff owns the short-lived fusion chain. */
UCLASS()
class PROJECT_RPG_API URPGElementFusionAbility final : public URPGGameplayAbility
{
	GENERATED_BODY()

public:
	URPGElementFusionAbility();
	static bool AllowsFusion(const APawn& Source, const UAbilitySystemComponent& ASC);
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override { return false; }
};
