#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/InteractionInterface.h"
#include "Subsystems/WorldSubsystem.h"
#include "GwangchonCart.generated.h"

class ARPGNonPlayerCharacter;
class ARPGPlayer;
class AGwangchonCart;
class UPointLightComponent;

UCLASS()
class UGwangchonField : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
};

UENUM()
enum class ECartPhase : uint8 { Normal, Danger, Delayed, Restored };

USTRUCT()
struct FCartState
{
    GENERATED_BODY()
    UPROPERTY() ECartPhase Phase = ECartPhase::Normal;
    UPROPERTY() float Until = 0;
    UPROPERTY() int32 Attempt = 0;
    UPROPERTY() uint8 Secured = 0;
    UPROPERTY() uint8 Wave = 0;
    UPROPERTY() uint8 Threats = 0;
    UPROPERTY() bool bWickReturned = false;
    UPROPERTY() TArray<int32> Helpers;
    UPROPERTY() TArray<FString> Names;
};

// A separate target for each connection keeps the timed lease and hit interruption
// private. Completion still competes for the same two bits on the field authority.
UCLASS()
class AGwangchonTask : public AActor, public IInteractionInterface
{
    GENERATED_BODY()
public:
    AGwangchonTask();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual bool CanOfferInteraction() const override;
    virtual bool CanApproveRidingTimedInteraction(APlayerController* PC) const override;
    virtual void Interact(APlayerController* PC) override;
    UFUNCTION(Server, Reliable) void ServerWork(APawn* Pawn, FGuid Expected);
    UFUNCTION(Client, Reliable) void ClientWork(APawn* Pawn, float Seconds, bool Completed);
    void UpdateWork();
    float FinishAt = 0;
    TWeakObjectPtr<APawn> Worker;
    uint32 FootRevision = 0;

    UPROPERTY(Replicated) TObjectPtr<AGwangchonCart> Cart;
    UPROPERTY(Replicated) FGuid Key;
    UPROPERTY(Replicated) uint8 Slot = 0;
    // Owner-only practice. 0 empty, 1 fibre, 2 twisted wick, 3 delivered.
    UPROPERTY(Replicated) uint8 Wick = 0;
    FString Prompt() const;
    UPROPERTY(Replicated) int32 Attempt = 0;
    bool bInterrupted = false;
    bool bWorking = false;
};

UCLASS()
class AGwangchonCart : public AActor
{
    GENERATED_BODY()
public:
    AGwangchonCart();
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    bool Available(const AGwangchonTask& Task) const;
    void StartWork();
    void OfferTask(APlayerController* PC, uint8 Slot);
#if !UE_BUILD_SHIPPING
    void Preview(FString Command);
#endif
    void FinishWork(AGwangchonTask& Task);
    void Help(ARPGPlayer* Player, const TCHAR* Action);
private:
    UPROPERTY(Replicated) FCartState State;
    UPROPERTY() TSubclassOf<ARPGNonPlayerCharacter> Creature;
    UPROPERTY() TObjectPtr<UPointLightComponent> Lamp;
    UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
    void DressBank();
    void AnimateWagon();
    TWeakObjectPtr<UStaticMeshComponent> Coach, Swing;
    FTransform RestPose;
    float SettleAt = -100;
    float Roll = 0;
    TArray<TWeakObjectPtr<AGwangchonTask>> Tasks;
    TArray<TWeakObjectPtr<ARPGNonPlayerCharacter>> Pack;
    TSet<TWeakObjectPtr<ARPGNonPlayerCharacter>> Ready;
    TSet<TWeakObjectPtr<ARPGPlayer>> Observed;
    TMap<TWeakObjectPtr<ARPGPlayer>, float> Fallen;
    TArray<TWeakObjectPtr<AActor>> Delayed, Loaded;
    float HardStop = 0;
    bool bLocalClock = false;
    float NextSound = 0;
    int32 LastVisual = INDEX_NONE;
    void SetPhase(ECartPhase Phase, float At);
    void Cleanup();
    void SpawnWave();
    void UpdatePack();
    void Observe(ARPGPlayer& Player);
    void UpdatePlayers();
    void Present();
    void Draw(AHUD* HUD, UCanvas* Canvas);
    float Now() const;
};