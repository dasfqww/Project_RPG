#pragma once
#include "GameFramework/Actor.h"
#include "Interface/InteractionInterface.h"
#include "RPGTreasureChest.generated.h"
class URPGLootSourceComponent;
class UAnimMontage;
class USceneComponent;
class UStaticMeshComponent;
UCLASS(Blueprintable)
class PROJECT_RPG_API ARPGTreasureChest : public AActor, public IInteractionInterface
{
    GENERATED_BODY()
public:
    ARPGTreasureChest();
    virtual void Interact(APlayerController* Controller) override;
    virtual bool CanOfferInteraction() const override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void TryOpen(APlayerController* Controller, const FGuid& Identity);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Loot") TObjectPtr<URPGLootSourceComponent> LootSource;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Loot") TObjectPtr<UStaticMeshComponent> ChestMesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Loot|Presentation") TObjectPtr<USceneComponent> LidHinge;
    UPROPERTY(EditInstanceOnly, Category="Loot|Presentation") TObjectPtr<UAnimMontage> OpeningMontage;

private:
    UFUNCTION()
    void OnRep_OpeningTime();
    UFUNCTION(NetMulticast, Unreliable)
    void MulticastPlayOpening(APawn* Opener);

    UPROPERTY(ReplicatedUsing=OnRep_OpeningTime)
    double OpeningServerTime = -1.0;

    double ReadServerTime() const;
    void UpdateLid();
};
