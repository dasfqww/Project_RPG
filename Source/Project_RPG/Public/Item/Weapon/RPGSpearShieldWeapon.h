#pragma once

#include "Item/Weapon/RPGPlayerWeapon.h"
#include "RPGSpearShieldWeapon.generated.h"

/** A single loadout item presenting the spear and shield on separate sockets. */
UCLASS()
class PROJECT_RPG_API ARPGSpearShieldWeapon : public ARPGPlayerWeapon
{
	GENERATED_BODY()

public:
	ARPGSpearShieldWeapon();
	virtual void ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeaponData|Presentation")
	TObjectPtr<UStaticMeshComponent> ShieldMesh;

	UPROPERTY(EditDefaultsOnly, Category = "WeaponData|Presentation")
	FTransform ShieldDrawnOffset = FTransform::Identity;

	UPROPERTY(EditDefaultsOnly, Category = "WeaponData|Presentation")
	FTransform ShieldStowedOffset = FTransform::Identity;
};
