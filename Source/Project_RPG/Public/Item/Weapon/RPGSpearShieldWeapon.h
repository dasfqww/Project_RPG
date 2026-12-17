#pragma once

#include "Item/Weapon/RPGPlayerWeapon.h"
#include "RPGSpearShieldWeapon.generated.h"

class UMaterialBillboardComponent;
class UMaterialInterface;
class UStaticMesh;
struct FStreamableHandle;

/** A single loadout item presenting the spear and shield on separate sockets. */
UCLASS()
class PROJECT_RPG_API ARPGSpearShieldWeapon : public ARPGPlayerWeapon
{
	GENERATED_BODY()

public:
	ARPGSpearShieldWeapon();
	virtual void ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeaponData|Presentation")
	TObjectPtr<UStaticMeshComponent> ShieldMesh;

	UPROPERTY(EditDefaultsOnly, Category = "WeaponData|Presentation")
	FTransform ShieldDrawnOffset = FTransform::Identity;

	UPROPERTY(EditDefaultsOnly, Category = "WeaponData|Presentation")
	FTransform ShieldStowedOffset = FTransform::Identity;

private:
	void PrepareSignals();
	void HideSignals();

	UPROPERTY() TSoftObjectPtr<UStaticMesh> SignalPlane;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> FormationMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> GlintMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Formation;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> ShieldGlint;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> SpearGlint;
	TSharedPtr<FStreamableHandle> SignalLoad;
	TWeakObjectPtr<USkeletalMeshComponent> DrawnMesh;
};
