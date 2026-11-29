#pragma once

#include "GameFramework/Actor.h"
#include "RPGWearableArmor.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/** Cosmetic actor spawned and removed by the authoritative equipment fragment. */
UCLASS(Blueprintable)
class PROJECT_RPG_API ARPGWearableArmor : public AActor
{
	GENERATED_BODY()

public:
	ARPGWearableArmor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void OnRep_AttachmentReplication() override;
	virtual void OnRep_Owner() override;

private:
	void RefreshWearer();

	UPROPERTY(EditDefaultsOnly, Category = "Armor")
	TObjectPtr<USkeletalMesh> ArmorMesh;

	UPROPERTY(VisibleAnywhere, Category = "Armor")
	TObjectPtr<USkeletalMeshComponent> Armor;
};
