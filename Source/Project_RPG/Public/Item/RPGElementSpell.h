#pragma once

#include "GameFramework/Actor.h"
#include "Combat/RPGApprovedHitContext.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "RPGElementSpell.generated.h"

class ARPGPlayerWeapon;
class URPGBossThreatComponent;
class UMaterialInterface;
class UStaticMesh;
class UNiagaraSystem;
struct FStreamableHandle;

UENUM()
enum class ERPGElementSpell : uint8
{
	FrostWave, FireZone, IceSpear, Fusion
};

/** Server-only source and encounter snapshot. An impact never acquires a new grant or encounter. */
struct PROJECT_RPG_API FRPGElementCast
{
	FRPGElementCast() = default;
	FRPGElementCast(APawn& Source, ARPGPlayerWeapon& Staff, FGameplayAbilitySpecHandle Grant);
	bool IsCurrent(APawn* Source) const;
	static ARPGPlayerWeapon* FindStaff(AActor* Avatar, FGameplayAbilitySpecHandle Grant);

	FRPGApprovedHitContext Lifetime;
	TWeakObjectPtr<ARPGPlayerWeapon> Weapon;
	TWeakObjectPtr<AController> Controller;
	FGameplayAbilitySpecHandle Handle;
	/** Present only for learned skills. The separate weapon handle must also remain current. */
	FGameplayAbilitySpecHandle ClassGrant;
	uint64 ClassActivation = 0;
	TMap<TWeakObjectPtr<URPGBossThreatComponent>, int32> Encounters;
};

/** One stationary replicated spell. Clients render the server placement without doing hit queries. */
UCLASS()
class PROJECT_RPG_API ARPGElementSpell final : public AActor
{
	GENERATED_BODY()
public:
	ARPGElementSpell();
	ERPGElementSpell GetSpell() const { return Spell; }

private:
	friend class URPGElementSpellAbility;
	friend class ARPGFireBoltProjectile;
	static void Release(APawn& Source, const FRPGElementCast& Cast, ERPGElementSpell Kind,
		const FTransform& Placement, const FGameplayEffectSpecHandle& DamageSpec);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void Pulse();
	void ApplyHit(APawn& Source, const FHitResult& Hit);
	void StartVisuals();

	UPROPERTY(Replicated)
	ERPGElementSpell Spell = ERPGElementSpell::FrostWave;
	UPROPERTY(Replicated)
	float SpearLength = 0.f;
	UPROPERTY()
	FGameplayEffectSpecHandle Damage;
	FRPGElementCast Origin;
	FTimerHandle PulseTimer;
	int32 Pulses = 0;
	bool bFused = false;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SignalPlane;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> WaveMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ZoneMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> LanceMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FusionMaterial;
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> FireFX;
	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> FusionFX;
	TSharedPtr<FStreamableHandle> VisualLoad;
};
