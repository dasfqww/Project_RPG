#pragma once

#include "Item/RPGBowArrowProjectile.h"
#include "RPGBowPiercingArrowProjectile.generated.h"

class URPGBowPiercingShotAbility;
class ARPGPlayerWeapon;

/** Reuses the Bow game's replicated tracer presentation and collision/guard route;
 * damage is admitted by the originating class skill execution, not a weapon grant. */
UCLASS()
class PROJECT_RPG_API ARPGBowPiercingArrowProjectile final : public ARPGBowArrowProjectile
{
	GENERATED_BODY()

public:
	ARPGBowPiercingArrowProjectile();

private:
	friend class URPGBowPiercingShotAbility;
	void InitializeCast(URPGBowPiercingShotAbility& Cast, uint64 Serial, ARPGPlayerWeapon& Weapon);
	virtual void OnProjectileBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) override;
	bool ShouldContinueAfterHostileOverlap() const;
	virtual bool ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit) override;

	TWeakObjectPtr<URPGBowPiercingShotAbility> OwningCast;
	uint64 CastSerial = 0;
	TSet<TWeakObjectPtr<APawn>> OverlappedPawns;
};
