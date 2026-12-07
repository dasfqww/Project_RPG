#include "Item/RPGBowRetreatArrowProjectile.h"

#include "Ability/Skill/RPGBowRetreatShotAbility.h"
#include "Components/BoxComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowRetreatArrowProjectile)

void ARPGBowRetreatArrowProjectile::InitializeCast(URPGBowRetreatShotAbility& Cast, uint64 Serial,
	ARPGPlayerWeapon& Weapon)
{
	if (!HasAuthority() || GetInstigator() != Weapon.GetOwner()) return;
	OwningCast = &Cast;
	CastSerial = Serial;
	ProjectileCollisionBox->IgnoreActorWhenMoving(&Weapon, true);
}

bool ARPGBowRetreatArrowProjectile::ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit)
{
	auto* Cast = OwningCast.Get();
	return HasAuthority() && Cast && Cast->ApplyRetreatHit(*this, CastSerial, Target, ServerHit);
}
