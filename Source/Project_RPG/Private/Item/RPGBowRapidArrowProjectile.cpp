#include "Item/RPGBowRapidArrowProjectile.h"

#include "Ability/Skill/RPGBowRapidShotAbility.h"
#include "Components/BoxComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowRapidArrowProjectile)

void ARPGBowRapidArrowProjectile::InitializeCast(URPGBowRapidShotAbility& Cast, uint64 Serial,
	ARPGPlayerWeapon& Weapon)
{
	if (!HasAuthority() || GetInstigator() != Weapon.GetOwner()) return;
	OwningCast = &Cast;
	CastSerial = Serial;
	ProjectileCollisionBox->IgnoreActorWhenMoving(&Weapon, true);
}

bool ARPGBowRapidArrowProjectile::ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit)
{
	auto* Cast = OwningCast.Get();
	return HasAuthority() && Cast && Cast->ApplyRapidHit(*this, CastSerial, Target, ServerHit);
}
