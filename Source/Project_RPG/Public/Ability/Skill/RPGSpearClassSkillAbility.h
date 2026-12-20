#pragma once

#include "Ability/Skill/RPGEquippedClassSkillAbility.h"
#include "RPGSpearClassSkillAbility.generated.h"

/** Class-owned spear skills. The skill definition selects the action, never the client input slot. */
UCLASS()
class PROJECT_RPG_API URPGSpearClassSkillAbility : public URPGEquippedClassSkillAbility
{
	GENERATED_BODY()
public:
	URPGSpearClassSkillAbility();
	virtual bool TryInterceptWeaponHit(APawn& Attacker, APawn& Defender) override;
	bool TryInterceptImpact(APawn& Attacker, APawn& Defender, const AActor& Threat);
	bool IsBarrier() const;

private:
	virtual bool CanStartClassSkill(const FGameplayAbilityActorInfo& Info, ARPGPlayerWeapon& Weapon,
		UAnimMontage& Montage) const override;
	virtual void OnClassMontageStarted() override;
	virtual void OnClassMontageNotify(FName NotifyName) override;
	virtual void OnClassMontageEnding() override;

	TWeakObjectPtr<UAbilitySystemComponent> BlockingASC;
	int32 StrikesConsumed = 0;
	bool bCountered = false;
};
