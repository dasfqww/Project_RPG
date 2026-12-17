#include "Item/RPGBowPiercingArrowProjectile.h"

#include "Ability/Skill/RPGBowPiercingShotAbility.h"
#include "Components/BoxComponent.h"
#include "Item/RPGProjectileStreak.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/RPGPlayerWeapon.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowPiercingArrowProjectile)

ARPGBowPiercingArrowProjectile::ARPGBowPiercingArrowProjectile()
{
	ProjectileDamagePolicy = EProjectileDamagePolicy::OnBeginOverlap;
	ProjectileCollisionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ProjectileCollisionBox->SetGenerateOverlapEvents(true);

	// The warm streak stays behind the piercing bolt and ends with its flight.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(
		TEXT("/Game/Effects/SkillSignals/M_LanceGlint.M_LanceGlint"));
	RPGProjectileStreak::Create(*this, *GetRootComponent(), Light.Object, 112.f, 34.f, 10.f);
}

void ARPGBowPiercingArrowProjectile::OnProjectileBeginOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority() || OtherActor == GetInstigator() || !IsValid(OtherActor)) return;
	if (auto* Pawn = Cast<APawn>(OtherActor))
	{
		if (OverlappedPawns.Contains(Pawn)) return;
		OverlappedPawns.Add(Pawn);
	}
	ProcessContinuingOverlap(OtherActor, OtherComp, SweepResult, [this] { return ShouldContinueAfterHostileOverlap(); });
}

bool ARPGBowPiercingArrowProjectile::ShouldContinueAfterHostileOverlap() const
{
	const auto* Cast = OwningCast.Get();
	return HasAuthority() && Cast && Cast->CanContinuePiercing(*this, CastSerial);
}

void ARPGBowPiercingArrowProjectile::InitializeCast(URPGBowPiercingShotAbility& Cast, uint64 Serial,
	ARPGPlayerWeapon& Weapon)
{
	if (!HasAuthority() || GetInstigator() != Weapon.GetOwner()) return;
	OwningCast = &Cast;
	CastSerial = Serial;
	ProjectileCollisionBox->IgnoreActorWhenMoving(&Weapon, true);
}

bool ARPGBowPiercingArrowProjectile::ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit)
{
	auto* Cast = OwningCast.Get();
	return HasAuthority() && Cast && Cast->ApplyPiercingHit(*this, CastSerial, Target, ServerHit);
}
