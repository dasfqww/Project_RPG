// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/InteractionInterface.h"
#include "Item/Manifest/RPGItemManifest.h"
#include "RPGPickUpBase.generated.h"

class USphereComponent;
class UDataTable;
class UStaticMeshComponent;
class ARPGPlayer;
class URPGItemBase;
class URPGItemNameWidget;
class UWidgetComponent;
class URPGPickupGrantComponent;
class URPGLootPresentationComponent;
class UAnimMontage;

UCLASS()
class PROJECT_RPG_API ARPGPickUpBase : public AActor, public IInteractionInterface
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ARPGPickUpBase();

	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	/** Read-only identity of this logical server drop, not a client grant parameter. */
	UFUNCTION(BlueprintPure, Category = "Pickup | Authority")
	FGuid GetPickupDropId() const { return PickupDropId; }
	
	

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool InitItemManifest(FItemManifest CopyOfManifest, FName InPoolName = NAME_None);
	/** Suspend pickup mesh simulation before collision is disabled for pooling. */
	void SuspendPoolPhysics();

	//void InitializePickUp(const TSubclassOf<URPGItemBase> BaseClass, const int32 InQuantity);

	void InitializeDrop(URPGItemBase* ItemToDrop, const int32 InQuantity);
	/** Initializes a fresh server drop without reviving the retired mutable item path. */
	virtual bool CanInitializeServerDropQuantity(int32 Quantity) const;
	virtual bool InitializeServerDropQuantity(int32 Quantity);
	void InitializeDropPresentation(const FVector& Origin, int32 Seed, const FHitResult* Ground);

	void PickedUp();
	void PresentConfirmedPickup(APawn* Collector);
	bool TryClaimPickup();
	void ReleasePickupClaim();
	void SetPickupQuantity(int32 Quantity);
	bool IsAvailableForPickup() const;
	bool CanSubmitPickup(const APlayerController* Controller) const;

protected:
	UPROPERTY(Transient, Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Pickup | Authority")
	FGuid PickupDropId;

	UPROPERTY(VisibleAnywhere, Category = "Pickup | Authority")
	TObjectPtr<URPGPickupGrantComponent> PickupGrantComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup | Presentation")
	TObjectPtr<URPGLootPresentationComponent> LootPresentation;

	UPROPERTY(EditDefaultsOnly, Category = "Pickup | Presentation")
	TObjectPtr<UAnimMontage> CollectMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Pickup | Presentation")
	TObjectPtr<UAnimMontage> CollectMontagePredecessor;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Pickup | Components")
	TObjectPtr<UStaticMeshComponent> PickupMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup | Item DataBase")
	TObjectPtr<UDataTable> ItemDataTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup | Item DataBase")
	FName DesiredItemID;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup | Item Reference")
	TObjectPtr<URPGItemBase> ItemReference;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup | Item Initialization")
	int32 ItemQuantity;

	UPROPERTY(EditDefaultsOnly, Category = "Pickup | Interaction")
	FInteractableData InstanceInteractableData;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UI")
	UWidgetComponent* ItemTextWidgetComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pick UP Interaction")
	TObjectPtr<USphereComponent> PickUpCollisionSphere;

	UPROPERTY(EditDefaultsOnly, Category = "Pickup | Interaction")
	TSubclassOf<URPGItemNameWidget> ItemNameWidgetClass;
	
	UPROPERTY(Replicated, EditAnywhere, Category = "Inventory")
	FItemManifest ItemManifest;

	UPROPERTY(ReplicatedUsing = OnRep_PickupAvailability)
	bool bIsAvailableForPickup = true;

	UFUNCTION()
	void OnRep_PickupAvailability();

	UFUNCTION()
	/*virtual void OnPickUpCollisionSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent, 
		AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, 
		const FHitResult& SweepResult);*/

	virtual void BeginFocus() override;
	virtual void EndFocus() override;
	virtual void BeginInteract() override;
	virtual void EndInteract() override;
	virtual void Interact(APlayerController* PlayerController) override;

	void UpdateInteractableData();

	virtual void TakePickup(APlayerController* PlayerController);

	FName OwningPoolName = NAME_None;

	/*UFUNCTION(BlueprintImplementableEvent, Category = "Inventory")
	void OnPickedUp();*/

	

#if WITH_EDITOR
	//virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

public:
	FORCEINLINE URPGItemBase* GetRPGItemData() const { return ItemReference; }
	virtual bool CanApproveRidingTimedInteraction(APlayerController* Controller) const override;
	virtual FGuid GetRidingTimedInteractionIdentity() const override { return GetPickupDropId(); }
	virtual bool CanOfferInteraction() const override;
	virtual bool TryBeginServerTimedInteraction(APlayerController& Controller) override;
	virtual void EndServerTimedInteraction(const FGuid& Identity, bool bCompleted) override;
	FORCEINLINE UWidgetComponent* GetWidgetComponent() const { return ItemTextWidgetComponent; }
	FORCEINLINE FItemManifest GetItemManifest() const { return ItemManifest; }

private:
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPresentPickup(APawn* Collector);

	bool IsInstantPickup() const;
	UPROPERTY(Transient, Replicated)
	bool bTimedPickupReserved = false;
	TWeakObjectPtr<APlayerController> TimedPickupController;
	bool bCompletingTimedPickup = false;
};
