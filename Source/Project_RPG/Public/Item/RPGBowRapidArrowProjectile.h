#pragma once

#include "Item/RPGBowArrowProjectile.h"
#include "RPGBowRapidArrowProjectile.generated.h"

class URPGBowRapidShotAbility;
class ARPGPlayerWeapon;

/** Reuses the Bow game's replicated tracer presentation and collision/guard route;
 * damage is admitted by the originating class skill execution, not a weapon grant. */
UCLASS()
class PROJECT_RPG_API ARPGBowRapidArrowProjectile final : public ARPGBowArrowProjectile
{
	GENERATED_BODY()

private:
	friend class URPGBowRapidShotAbility;
	void InitializeCast(URPGBowRapidShotAbility& Cast, uint64 Serial, ARPGPlayerWeapon& Weapon);
	virtual bool ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit) override;

	TWeakObjectPtr<URPGBowRapidShotAbility> OwningCast;
	uint64 CastSerial = 0;
};
