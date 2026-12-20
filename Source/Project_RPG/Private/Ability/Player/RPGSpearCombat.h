#pragma once

#include "CoreMinimal.h"

class AActor;
class APawn;
class ARPGSpearShieldWeapon;
class UAbilitySystemComponent;
class UAnimMontage;
struct FGameplayAbilityActorInfo;
struct FRPGHitQueryResult;

// Weapon actions and class casts share geometry and timing. Each grant path validates
// its own active execution before calling these rules and applies its own damage spec.
namespace RPGSpearCombat
{
	bool CanAdvance(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage);
	bool QueryStrike(APawn& Pawn, ARPGSpearShieldWeapon& Spear, int32 TargetLimit, TArray<FRPGHitQueryResult>& Hits);
	void RecoverStamina(UAbilitySystemComponent& ASC);
	bool TryCounter(bool& bCountered, float Position);
	bool IsBarrierWindow(float Position);
	bool TryIntercept(APawn& Attacker, APawn& Defender, const AActor& Threat, UAbilitySystemComponent& ASC,
		TFunctionRef<bool()> BlockImpact);
}
