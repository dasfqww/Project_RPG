#pragma once

#include "UObject/Interface.h"
#include "RPGClassSkillPolicy.generated.h"

class AActor;
class UAbilitySystemComponent;
class URPGComboSkillAbility;
class URPGGameplayAbility_SkillContainer;

enum class ERPGClassCombatChange : uint8
{
	Revoked,
	EquipmentChanged
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class URPGClassSkillPolicy : public UInterface
{
	GENERATED_BODY()
};

/** Optional combat policy supplied by the class's configured identity.
 * Skill callbacks use the CDO, including while the identity is locked.
 * Lifecycle callbacks go to granted instances, which own any mutable state.
 */
class PROJECT_RPG_API IRPGClassSkillPolicy
{
	GENERATED_BODY()
public:
	static IRPGClassSkillPolicy* FindFor(const AActor* Avatar);
	static void NotifyCombatContextChanged(AActor* Avatar, ERPGClassCombatChange Change);

	virtual bool CanCommitClassSkill(const URPGGameplayAbility_SkillContainer& Skill) const = 0;
	/** After GAS commit, once per cast. No refund on cancellation. */
	virtual bool CommitClassSkill(URPGGameplayAbility_SkillContainer& Skill,
		float& OutDamageMultiplier, bool& OutSuppressHitGain) const = 0;
	/** First server-confirmed hit only; never client target claims or per-target/tick grants. */
	virtual void OnClassSkillHitConfirmed(URPGGameplayAbility_SkillContainer& Skill) const = 0;

	virtual bool UsesConfirmedIdentityGain(const AActor* Avatar) const { return false; }
	virtual bool BlocksSkillConfiguration(const AActor* Avatar) const { return false; }
	virtual bool SuppressesBasicComboGain(const AActor* Avatar) const { return false; }
	virtual void OnBasicComboCompleted(URPGComboSkillAbility& Combo) const {}

protected:
	virtual void OnCombatContextChanged(AActor& Avatar, UAbilitySystemComponent& ASC, ERPGClassCombatChange Change) {}
};
