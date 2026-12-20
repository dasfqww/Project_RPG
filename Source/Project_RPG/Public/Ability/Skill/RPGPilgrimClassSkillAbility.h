#pragma once

#include "Ability/Skill/RPGEquippedClassSkillAbility.h"
#include "GameplayEffect.h"
#include "RPGPilgrimClassSkillAbility.generated.h"

/** The server consumes the release marker once, including on a miss. */
UCLASS(Blueprintable)
class PROJECT_RPG_API URPGPilgrimClassSkillAbility : public URPGEquippedClassSkillAbility
{
	GENERATED_BODY()

public:
	URPGPilgrimClassSkillAbility();

private:
	virtual bool CanStartClassSkill(const FGameplayAbilityActorInfo& Info, ARPGPlayerWeapon& Weapon,
		UAnimMontage& Montage) const override;
	virtual void OnClassMontageStarted() override;
	virtual void OnClassMontageNotify(FName NotifyName) override;

	bool bReleased = false;
};

/** Companionship is a class-owned passive, never an extra action-bar slot. */
UCLASS()
class PROJECT_RPG_API URPGPilgrimCompanionshipAbility final : public URPGGameplayAbility
{
	GENERATED_BODY()

public:
	URPGPilgrimCompanionshipAbility();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* RelevantTags = nullptr) const override { return false; }
};

UCLASS()
class PROJECT_RPG_API URPGPilgrimHealingEffect final : public UGameplayEffect
{
	GENERATED_BODY()

public:
	URPGPilgrimHealingEffect();
};
