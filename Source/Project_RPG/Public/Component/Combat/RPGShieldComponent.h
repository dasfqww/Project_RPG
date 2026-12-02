#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/RPGApprovedHitContext.h"
#include "Component/Combat/RPGShieldStyle.h"
#include "Engine/NetSerialization.h"
#include "RPGShieldComponent.generated.h"

class UAbilitySystemComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UStaticMeshComponent;
struct FOnAttributeChangeData;

USTRUCT(BlueprintType)
struct PROJECT_RPG_API FRPGShieldPresentation
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) float Remaining = 0.f;
	/** Authoritative world time, not a duration to restart on replication. */
	UPROPERTY(BlueprintReadOnly) float ExpiresAt = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRPGShieldChanged, const FRPGShieldPresentation&, State);

/** Transient, authority-owned damage absorption. No item IDs, persistence, client mutation or Tick. */
UCLASS(ClassGroup = (RPG), meta = (BlueprintSpawnableComponent))
class PROJECT_RPG_API URPGShieldComponent final : public UActorComponent
{
	GENERATED_BODY()
public:
	URPGShieldComponent();
	static URPGShieldComponent* FindOrCreate(AActor* Owner);
	bool GrantOrRefresh(const FGuid& Source, float HealthFraction, float DurationSeconds, ERPGShieldStyle Style = ERPGShieldStyle::Arcane);
	void RemoveSource(const FGuid& Source);
	void ClearShields();
	/** Returns the part still payable from health. Direct health changes never call this. */
	float AbsorbDamage(float Damage, const FHitResult* Hit = nullptr, const AActor* DamageSource = nullptr);
	UFUNCTION(BlueprintPure, Category = "RPG|Shield") FRPGShieldPresentation GetShieldState() const { return State; }
	UPROPERTY(BlueprintAssignable, Category = "RPG|Shield") FRPGShieldChanged OnShieldChanged;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
	struct FEntry
	{
		float Remaining = 0.f, Fraction = 0.f, Expires = 0.f;
		ERPGShieldStyle Style = ERPGShieldStyle::Arcane;
		FRPGApprovedHitContext Lifetime;
	};
	TMap<FGuid, FEntry> Entries;
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle HealthChanged, MaximumChanged;
	FTimerHandle ExpiryTimer;
	bool BindAttributes();
	void Refresh();
	void HandleHealthChanged(const FOnAttributeChangeData& Change);
	void HandleMaximumChanged(const FOnAttributeChangeData& Change);
	UFUNCTION() void OnRep_State();
	UPROPERTY(ReplicatedUsing = OnRep_State) FRPGShieldPresentation State;

	UPROPERTY(ReplicatedUsing = OnRep_Appearance) FRPGShieldAppearance Appearance;
	UFUNCTION() void OnRep_Appearance();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShieldHit(ERPGShieldStyle Style, FVector_NetQuantizeNormal Direction, bool bShattered, float StartedAt);

	UPROPERTY() TObjectPtr<UStaticMesh> SphereAsset;
	UPROPERTY() TObjectPtr<UStaticMesh> PlaneAsset;
	UPROPERTY() TObjectPtr<UMaterialInterface> ArcaneMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> HolyMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SealMaterial;
	UPROPERTY() TObjectPtr<UNiagaraSystem> HolyShards;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Seal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShellMaterial;
	FTimerHandle ShatterTimer;
	int32 NextRipple = 0;
	float RenderedStart = -1.f;
	ERPGShieldStyle RenderedStyle = ERPGShieldStyle::Arcane;
	FVector GetShieldRadii() const;
	FVector GetHitDirection(const FHitResult* Hit, const AActor* DamageSource) const;
	void ShowShell(ERPGShieldStyle Style, float StartedAt);
	void RemoveVisuals();
	void LoadVisualAssets();
};
