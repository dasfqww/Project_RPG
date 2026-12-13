#pragma once

#include "Ability/Player/RPGSpearCombatAbility.h"
#include "RPGSpearTechniques.generated.h"

UCLASS()
class PROJECT_RPG_API URPGSpearAdvanceAbility final : public URPGSpearCombatAbility
{
	GENERATED_BODY()
public:
	URPGSpearAdvanceAbility();
private:
	virtual bool CanStart(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage) const override;
};

UCLASS()
class PROJECT_RPG_API URPGSpearFlurryAbility final : public URPGSpearCombatAbility
{
	GENERATED_BODY()
public:
	URPGSpearFlurryAbility();
};

UCLASS()
class PROJECT_RPG_API URPGSpearBarrierAbility final : public URPGSpearCombatAbility
{
	GENERATED_BODY()
public:
	URPGSpearBarrierAbility();
	static bool TryProtectAlly(APawn& Attacker, APawn& Ally, const AActor* Projectile = nullptr);
private:
	virtual bool BlockImpact(UAbilitySystemComponent& ASC, float Position) override;
};
