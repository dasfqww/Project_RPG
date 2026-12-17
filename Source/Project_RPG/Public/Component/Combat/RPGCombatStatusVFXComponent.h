#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/RPGSlowTypes.h"
#include "Combat/RPGBurnTypes.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "RPGCombatStatusVFXComponent.generated.h"

class UAbilitySystemComponent;
class URPGCombatControlComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class UParticleSystem;
class UParticleSystemComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialBillboardComponent;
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
	/** Local presentation of an explicit, successful server cleanse. */
	void PlayCleanseBurst(uint32 Recovery, double ServerTimestamp);

private:
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> BurnBody;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UNiagaraSystem> CleanseVisual;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> CleanseMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UStaticMesh> BodyMesh;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> BodyMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UStaticMesh> MarkerMesh;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> MarkerMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> FocusMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> FocusLight;
	FDelegateHandle FocusTagHandle;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> AdditionalMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Combat|Status VFX") TSoftObjectPtr<UMaterialInterface> PoisonCloudMaterial;

	// Optional local Fab assets. Never make public builds depend on their presence.
	TSoftObjectPtr<UParticleSystem> OptionalColdAura;
	TSoftObjectPtr<UParticleSystem> OptionalBleedBurst;

	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> BurnInstance;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> CleanseInstance;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CleanseGround;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> CleanseSparks;
	UPROPERTY(Transient) TObjectPtr<UParticleSystemComponent> ColdInstance;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SlowMarker;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> DefenseMarker;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> VulnerabilityMarker;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> AdditionalMarkers;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RootGround;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PoisonClouds;
	UPROPERTY(Transient) TObjectPtr<UParticleSystemComponent> BleedBurst;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BleedSpray;
	TArray<FDelegateHandle> AdditionalTagHandles;
	uint32 LastBleedPulse = 0;
	double BleedSprayTime = -1.;
	double PendingCleanseTime = -1.;
	double CleanseStopTime = 0.;
	uint32 PendingCleanseRecovery = 0;
	bool bObservedBleed = false;
	TWeakObjectPtr<URPGCombatControlComponent> Control;
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle DefenseTagHandle, VulnerabilityTagHandle, DeathTagHandle, HealthHandle;
	TSharedPtr<FStreamableHandle> AssetLoad;
	TSharedPtr<FStreamableHandle> PoisonAssetLoad;
	TSharedPtr<FStreamableHandle> CleanseAssetLoad;
	TSharedPtr<FStreamableHandle> AdditionalAssetLoad;
	uint32 PresentationRecovery = 0;
	bool bHaveRecovery = false;
	bool bAssetsReady = false;
	bool bEnding = false;
	bool bRefreshing = false;
	bool bHaveStatObservation = false;
	friend struct FRPGCombatStatusVFXTestAccess;
	friend struct FRPGAdditionalDebuffTestAccess;
	friend struct FRPGCleanseTestAccess;
	void LoadAssets();
	void OnAssetsLoaded();
	void UnbindASC();
	void Refresh();
	void ClearEffects();
	enum class EBodyMark { FracturedShield, Vulnerability };
	UStaticMeshComponent* CreateMarker(UStaticMesh& Mesh, UMaterialInterface& Material, FVector Scale, float HeightOffset, bool bAbsoluteRotation);
	void SetBodyMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bActive, EBodyMark Kind);
	void SetFocusReady(bool bShow);
	void SetSlow(bool bShow);
	void SetBurn(bool bShow);
	void SetPoison(bool bShow);
	bool UpdateCleanse(double ServerNow, double LocalNow, uint32 Recovery);
	bool RefreshAdditionalMarks(UAbilitySystemComponent& ASC, URPGCombatControlComponent& CombatControl);
	void SetAdditionalMarker(TObjectPtr<UStaticMeshComponent>& Marker, bool bShow, int32 Pattern);
	void OnTagChanged(FGameplayTag Tag, int32 Count);
	void OnHealthChanged(const FOnAttributeChangeData& Data);
	UFUNCTION() void OnSlowChanged(const FRPGSlowPresentationState& State);
	UFUNCTION() void OnBurnChanged(const FRPGBurnPresentationState& State);
};
