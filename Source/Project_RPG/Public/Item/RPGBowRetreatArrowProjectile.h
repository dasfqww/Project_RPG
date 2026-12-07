#pragma once

#include "Item/RPGBowArrowProjectile.h"
#include "RPGBowRetreatArrowProjectile.generated.h"

class URPGBowRetreatShotAbility;
class ARPGPlayerWeapon;

/** Reuses the Bow game's replicated tracer presentation and collision/guard route;
 * damage is admitted by the originating class skill execution, not a weapon grant. */
UCLASS()
class PROJECT_RPG_API ARPGBowRetreatArrowProjectile final : public ARPGBowArrowProjectile
{
	GENERATED_BODY()

private:
	friend class URPGBowRetreatShotAbility;
	void InitializeCast(URPGBowRetreatShotAbility& Cast, uint64 Serial, ARPGPlayerWeapon& Weapon);
	virtual bool ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit) override;

	TWeakObjectPtr<URPGBowRetreatShotAbility> OwningCast;
	uint64 CastSerial = 0;
};
