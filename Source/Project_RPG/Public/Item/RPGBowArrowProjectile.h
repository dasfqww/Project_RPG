#pragma once

#include "Item/RPGProjectileBase.h"
#include "Combat/RPGApprovedHitContext.h"
#include "GameplayAbilitySpecHandle.h"
#include "RPGBowArrowProjectile.generated.h"

class ARPGPlayerWeapon;
class URPGBossThreatComponent;
class UStaticMeshComponent;

/** Stylized game projectile; clients display replicated movement only. */
UCLASS()
class PROJECT_RPG_API ARPGBowArrowProjectile final : public ARPGProjectileBase
{
	GENERATED_BODY()

public:
	ARPGBowArrowProjectile();

private:
	friend class URPGBowBasicShotAbility;
	void InitializeShot(APawn& Source, ARPGPlayerWeapon& Weapon, FGameplayAbilitySpecHandle Handle,
		const FGameplayEffectSpecHandle& DamageSpec);

	virtual void BeginPlay() override;
	virtual bool ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit) override;

	UPROPERTY(VisibleDefaultsOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> ShotVisual;

	FRPGApprovedHitContext SourceLifetime;
	TWeakObjectPtr<ARPGPlayerWeapon> ShotWeapon;
	TWeakObjectPtr<AController> ShotController;
	FGameplayAbilitySpecHandle GrantHandle;
	TMap<TWeakObjectPtr<URPGBossThreatComponent>, int32> BossEncounters;
};
