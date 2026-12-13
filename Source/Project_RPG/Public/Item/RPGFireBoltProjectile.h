#pragma once

#include "Item/RPGProjectileBase.h"
#include "Combat/RPGApprovedHitContext.h"
#include "GameplayAbilitySpecHandle.h"
#include "RPGFireBoltProjectile.generated.h"

class ARPGPlayerWeapon;
class URPGBossThreatComponent;
class UStaticMeshComponent;
class UNiagaraSystem;
struct FStreamableHandle;

/** A server-authoritative fire spell with cosmetic hand alignment on rendering peers. */
UCLASS()
class PROJECT_RPG_API ARPGFireBoltProjectile final : public ARPGProjectileBase
{
	GENERATED_BODY()

public:
	ARPGFireBoltProjectile();

private:
	friend class URPGFireBoltAbility;
	void InitializeShot(APawn& Source, ARPGPlayerWeapon& Weapon, FGameplayAbilitySpecHandle Handle,
		const FGameplayEffectSpecHandle& DamageSpec);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ApplyDamageFromImpact(APawn* Target, const FHitResult& ServerHit) override;

	UPROPERTY(VisibleDefaultsOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> FireCore;

	UPROPERTY()
	TObjectPtr<USceneComponent> FireOrigin;
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> FlameEffect;
	TSharedPtr<FStreamableHandle> FlameLoad;

	FVector HandOffset = FVector::ZeroVector;
	float LaunchTime = 0.f;

	FRPGApprovedHitContext SourceLifetime;
	TWeakObjectPtr<ARPGPlayerWeapon> ShotWeapon;
	TWeakObjectPtr<AController> ShotController;
	FGameplayAbilitySpecHandle GrantHandle;
	TMap<TWeakObjectPtr<URPGBossThreatComponent>, int32> BossEncounters;
};
