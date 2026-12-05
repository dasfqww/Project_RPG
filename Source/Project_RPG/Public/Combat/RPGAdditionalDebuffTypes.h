#pragma once

#include "Combat/RPGBurnTypes.h"
#include "Combat/RPGCombatImmunityTypes.h"
#include "RPGAdditionalDebuffTypes.generated.h"

class UGameplayAbility;
struct FGameplayAbilitySpec;

/** Optional approved-hit effects. Zero values disable each status independently. */
USTRUCT(BlueprintType)
struct PROJECT_RPG_API FRPGAdditionalDebuffSettings
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FRPGBurnSettings Poison;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FRPGBurnSettings Bleed;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="10", Units="s")) float SilenceSeconds = 0.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="10", Units="s")) float RootSeconds = 0.f;
	bool IsValid() const;
	float Duration(ERPGCombatEffectKind Kind) const;
	const FRPGBurnSettings* Periodic(ERPGCombatEffectKind Kind) const;
};

namespace RPGAdditionalDebuff
{
	inline constexpr ERPGCombatEffectKind Kinds[] = {ERPGCombatEffectKind::Poison, ERPGCombatEffectKind::Bleed, ERPGCombatEffectKind::Silence, ERPGCombatEffectKind::Root};
	PROJECT_RPG_API FGameplayTag StatusTag(ERPGCombatEffectKind Kind);
	PROJECT_RPG_API FGameplayTag ImmunityTag(ERPGCombatEffectKind Kind);
	PROJECT_RPG_API bool IsRooted(const AActor* Actor);
	/** Silence blocks new skill casts; ordinary movement, basic attacks, passives and reactions remain available. */
	PROJECT_RPG_API bool BlocksAbility(const AActor* Actor, const UGameplayAbility* Ability, const FGameplayAbilitySpec* Spec);
	PROJECT_RPG_API bool SetGrantedSettings(FGameplayAbilitySpec& Spec, const FRPGAdditionalDebuffSettings& Settings);
	PROJECT_RPG_API FRPGAdditionalDebuffSettings GetGrantedSettings(const FGameplayAbilitySpec* Spec);
}
