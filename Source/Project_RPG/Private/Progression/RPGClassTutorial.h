#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class UGameplayAbility;

// The authenticated class selects the objectives. A different equipped weapon or slot order
// must never change either the required skill or the completion rule.
struct FRPGClassTutorial
{
	FGameplayTag BasicAttack;
	TSubclassOf<UGameplayAbility> BasicAbility;
	FGameplayTag MovementSkill;
	FGameplayTag SecondSkill;
	FGameplayTag AreaPracticeSkill;
	bool bRequiresMaximumCharge;
	FText MovementLabel;
	FText SecondLabel;
	FText PracticeLabel;
	FText MovementHint;
	FText ContributionHint;
	// A caster without a movement skill must reach the marker by rolling before casting inside it.
	bool bEvadeBeforeMovementSkill = false;

	static const FRPGClassTutorial* Find(FName ClassId);
	static const FRPGClassTutorial* ForActor(const AActor* Actor);
	static const FRPGClassTutorial* ForGuide(const AActor* Actor);
	bool MatchesBasicAttack(const UGameplayAbility& Ability) const;
	bool FinishedRequiredShots(const UGameplayAbility& Ability) const;
};
