#pragma once

#include "GameFramework/Actor.h"
#include "RPGWearableArmor.generated.h"

struct FStreamableHandle;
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

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void RefreshWearer();

private:
	TSharedPtr<FStreamableHandle> PendingFit;

	UPROPERTY(EditDefaultsOnly, Category = "Armor")
	TObjectPtr<USkeletalMesh> ArmorMesh;

	UPROPERTY(VisibleAnywhere, Category = "Armor")
	TObjectPtr<USkeletalMeshComponent> Armor;
};
