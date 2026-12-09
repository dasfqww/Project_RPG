#pragma once

#include "Combat/RPGApprovedHitContext.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/Actor.h"
#include "Security/RPGSecurityTypes.h"
#include "RPGBowSnareTrap.generated.h"

class ARPGPlayerWeapon;
class URPGBossThreatComponent;
class URPGSkillDefinition;
class URPGBowSnareTrapAbility;

/** A replicated ground rune. Only its server instance searches for an entering opponent. */
UCLASS()
class PROJECT_RPG_API ARPGBowSnareTrap final : public AActor
{
	GENERATED_BODY()
public:
	ARPGBowSnareTrap();

private:
	friend class URPGBowSnareTrapAbility;
	void Initialize(URPGBowSnareTrapAbility& Ability, ARPGPlayerWeapon& Weapon,
		FGameplayAbilitySpecHandle Grant, const FGameplayEffectSpecHandle& Damage,
		const FRPGSkillSecurityProfile& Limits, const FRPGAdditionalDebuffSettings& Effects);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	bool HasCurrentOwner() const;
	void CheckForOpponent();
	bool ApplyTo(APawn& Target, const FHitResult& Hit);

	FRPGApprovedHitContext SourceLife;
	TWeakObjectPtr<AController> SourceController;
	TWeakObjectPtr<ARPGPlayerWeapon> SourceBow;
	TWeakObjectPtr<const URPGSkillDefinition> Definition;
	TWeakObjectPtr<UClass> SkillClass;
	FGameplayAbilitySpecHandle GrantHandle;
	UPROPERTY(Transient)
	FGameplayEffectSpecHandle DamageSpec;
	FRPGSkillSecurityProfile Security;
	FRPGAdditionalDebuffSettings Debuffs;
	TMap<TWeakObjectPtr<URPGBossThreatComponent>, int32> Encounters;
	FTimerHandle CheckTimer;
	bool bSpent = false;
};
