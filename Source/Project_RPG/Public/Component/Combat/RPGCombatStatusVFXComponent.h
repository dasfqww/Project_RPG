#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/RPGSlowTypes.h"
#include "Combat/RPGBurnTypes.h"
#include "RPGCombatStatusVFXComponent.generated.h"

class UAbilitySystemComponent;
class URPGCombatControlComponent;
class UFXSystemComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class UParticleSystem;
class UParticleSystemComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
struct FOnAttributeChangeData;
struct FStreamableHandle;

namespace RPGStatusVFX
{
	/** Replicated status timestamps are presentation-only. */
	inline bool IsCurrent(bool bActive, uint32 Revision, uint32 CurrentRevision, double End, double Now)
	{
		return bActive && Revision == CurrentRevision && FMath::IsFinite(End) && FMath::IsFinite(Now)
			&& (End == 0. || End > Now);
	}

}

/** Non-replicated observer of existing slow/burn snapshots and replicated debuff GAS tags.
 * No effect application, damage, RPC, or movement authority resides here.
 * Stun retains the existing dedicated presentation path in CombatControlComponent.
 * Hit reactions (stagger, knockback, airborne) remain outside this component.
 */
UCLASS(ClassGroup=(RPG))
class PROJECT_RPG_API URPGCombatStatusVFXComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URPGCombatStatusVFXComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	void InitializeWithAbilitySystem(UAbilitySystemComponent& ASC);
	void ResetPresentation();

private:
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> BurnBody;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> DefenseBreak;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> VulnerabilityImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UStaticMesh> MarkerMesh;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> MarkerMaterial;

	// Optional local Fab assets. Never make public builds depend on their presence.
	TSoftObjectPtr<UParticleSystem> OptionalColdAura;

	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> BurnInstance;
	UPROPERTY(Transient) TObjectPtr<UParticleSystemComponent> ColdInstance;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SlowMarker;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> DefenseMarker;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> VulnerabilityMarker;
	TWeakObjectPtr<URPGCombatControlComponent> Control;
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle DefenseTagHandle, VulnerabilityTagHandle, DeathTagHandle, HealthHandle;
	TSharedPtr<FStreamableHandle> AssetLoad;
	struct FTransientEffect
	{
		TWeakObjectPtr<UFXSystemComponent> Component;
		double DestroyAt = 0.;
	};
	TArray<FTransientEffect> TransientEffects;
	uint32 PresentationRecovery = 0;
	bool bHaveRecovery = false;
	bool bAssetsReady = false;
	bool bEnding = false;
	bool bRefreshing = false;
	bool bHaveStatObservation = false;
	bool bDefenseObserved = false;
	bool bVulnerabilityObserved = false;
	friend struct FRPGCombatStatusVFXTestAccess;
	void LoadAssets();
	void OnAssetsLoaded();
	void UnbindASC();
	void Refresh();
	void ClearEffects();
	void SetMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bShow, FLinearColor Color, float Pattern, float RadiusMultiplier);
	void SetSlow(bool bShow);
	void SetBurn(bool bShow);
	void PlayImpact(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, float Scale);
	void TrackImpact(UFXSystemComponent* Effect);
	void OnTagChanged(FGameplayTag Tag, int32 Count);
	void OnHealthChanged(const FOnAttributeChangeData& Data);
	UFUNCTION() void OnSlowChanged(const FRPGSlowPresentationState& State);
	UFUNCTION() void OnBurnChanged(const FRPGBurnPresentationState& State);
};
