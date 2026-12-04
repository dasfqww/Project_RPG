#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/RPGStaggerTypes.h"
#include "Combat/RPGKnockbackTypes.h"
#include "Combat/RPGAirborneTypes.h"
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
	/** Replicated timestamps are presentation-only. Do not replay historical impacts for joining observers. */
	inline bool IsCurrent(bool bActive, uint32 Revision, uint32 CurrentRevision, double End, double Now)
	{
		return bActive && Revision == CurrentRevision && FMath::IsFinite(End) && FMath::IsFinite(Now)
			&& (End == 0. || End > Now);
	}

	struct FImpactCursor
	{
		uint32 Execution = 0;
		uint32 Recovery = 0;
		bool Consume(uint32 NextExecution, uint32 NextRecovery, double StartedAt, double Now)
		{
			if (!NextExecution || (Execution == NextExecution && Recovery == NextRecovery)) return false;
			Execution = NextExecution;
			Recovery = NextRecovery;
			return FMath::IsFinite(StartedAt) && FMath::IsFinite(Now) && StartedAt >= 0.
				&& Now - StartedAt >= -.15 && Now - StartedAt <= .65;
		}
	};
}

/** Non-replicated observer of existing authoritative CC snapshots and replicated GAS tags.
 * No effect application, damage, RPC, or movement authority resides here.
 * Stun retains the existing dedicated presentation path in CombatControlComponent.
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
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> StaggerImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> KnockbackImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> AirborneImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> LandingImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> BurnBody;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> DefenseBreak;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> VulnerabilityImpact;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UStaticMesh> MarkerMesh;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> MarkerMaterial;

	// Optional local Fab assets. Never make public builds depend on their presence.
	TSoftObjectPtr<UParticleSystem> OptionalColdAura;
	TSoftObjectPtr<UParticleSystem> OptionalUppercut;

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
	RPGStatusVFX::FImpactCursor StaggerCursor, KnockbackCursor, LaunchCursor, LandingCursor;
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
	void PlayOptionalUppercut(const FVector& Location, const FRotator& Rotation, float Scale);
	void TrackImpact(UFXSystemComponent* Effect);
	void OnTagChanged(FGameplayTag Tag, int32 Count);
	void OnHealthChanged(const FOnAttributeChangeData& Data);
	UFUNCTION() void OnStaggerChanged(const FRPGStaggerState& State);
	UFUNCTION() void OnKnockbackChanged(const FRPGKnockbackState& State);
	UFUNCTION() void OnAirborneChanged(const FRPGAirborneState& State);
	UFUNCTION() void OnSlowChanged(const FRPGSlowPresentationState& State);
	UFUNCTION() void OnBurnChanged(const FRPGBurnPresentationState& State);
};
