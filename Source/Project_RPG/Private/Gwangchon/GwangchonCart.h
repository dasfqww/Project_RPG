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

enum class ECartHelp : uint8 { Damage = 1, Control = 2, Heal = 4, Cargo = 8 };

// Anonymous, newest first. Unix seconds are formatted in the reader's local time.
USTRUCT()
struct FFreightEntry
{
    GENERATED_BODY()
    UPROPERTY() int32 Number = 0;
    UPROPERTY() int64 Started = 0;
    UPROPERTY() int64 Delivered = 0;
    UPROPERTY() int64 Answered = 0;
    UPROPERTY() bool bRescued = false;
};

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
    UPROPERTY() bool bAwaiting = false;
    UPROPERTY() bool bRelieved = false;
    UPROPERTY() int32 Round = 0;
    UPROPERTY() int64 Started = 0;
    UPROPERTY() TArray<FFreightEntry> Journal;
    UPROPERTY() TArray<int32> Helpers;
    UPROPERTY() TArray<FString> Names;
    UPROPERTY() TArray<uint8> Actions;
};

// A separate target for each connection keeps the timed lease and hit interruption
// private. Completion still competes for the same two bits on the field authority.
UENUM()
enum class ECartPair : uint8 { Free, Sent, Received, Walking };

UENUM()
enum class ECartWork : uint8 { Started, Completed, Interrupted, Hit, Relieved };

USTRUCT()
struct FCartInvite
{
    GENERATED_BODY()
    UPROPERTY() ECartPair Mode = ECartPair::Free;
    UPROPERTY() int32 Peer = INDEX_NONE;
    UPROPERTY() FGuid Token;
};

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
    UFUNCTION(Client, Reliable) void ClientWork(APawn* Pawn, ECartWork Result);
    void UpdateWork();
    float LocalStart = -1;
    float LocalDuration = 0;
    FString WorkingLabel;
    UPROPERTY(ReplicatedUsing=OnRep_Invite) FCartInvite Invite;
    UFUNCTION() void OnRep_Invite();
    UFUNCTION(Server, Reliable) void ServerReply(FGuid Expected, int32 Peer, bool Accept);
    void ResetInvite();
    void SetPeer(ECartPair Mode, int32 Id);
    TSet<int32> Declined;
    void Confirm();
    void Decline();
    void Cycle();
    bool CanRespond() const;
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
    // Only for a server-approved hit on a creature in this attempt.
    static bool CanShareMercy(ARPGPlayer& Caster, ARPGPlayer& Ally, const AActor* Hit);
    void StartWork();
    // Server lookup only. Walking conveys no party privileges.
    static APlayerController* FindWalkingPeer(APlayerController* Player);
    void Respond(AGwangchonTask& Owner, int32 Peer, bool Accept);
    void OfferTask(APlayerController* PC, uint8 Slot);
#if !UE_BUILD_SHIPPING
    void Preview(FString Command);
#endif
    void FinishWork(AGwangchonTask& Task);
    void Help(ARPGPlayer* Player, ECartHelp Action);
private:
    UPROPERTY(Replicated) FCartState State;
    UPROPERTY() TSubclassOf<ARPGNonPlayerCharacter> Creature;
    UPROPERTY() TObjectPtr<UPointLightComponent> Lamp;
    UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
    TWeakObjectPtr<class UAudioComponent> Forest;
    void DressBank();
    FString WorkNotice;
    float NoticeUntil = 0;
    bool bNoticeSuccess = false;
    friend class AGwangchonTask;
    bool bLastWick = false;
    float LashAt[2] = {-100, -100};
    struct FLoad
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FTransform Rest;
        int32 Side;
    };
    TArray<FLoad> Cargo;
    void AnimateWagon();
    void ClearSightline();
    void RestoreWagon();
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Originals;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> CameraBlockers;
    bool bCutaway = false;
    float NextAuthorityUpdate = 0;
    float LastPose = -1;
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
    bool bTown = false;
    bool bManaged = false;
    FString Directory;
    int64 Version = 0;
    int64 LastSnapshot = 0;
    float NextPoll = 0;
    FGuid Pending;
    FString Order;
    FString Action;
    void SyncRoad();
    void RequestRoad(const TCHAR* Operation);
    void DrawLedger(AHUD* HUD, UCanvas* Canvas, APlayerController* PC);
    void PresentTown();
    void TurnPage();
    int32 Page = INDEX_NONE;
    float LastTurn = -1;
    TWeakObjectPtr<UPointLightComponent> Oven;
    TWeakObjectPtr<class UAudioComponent> Hearth;
    float NextSound = 0;
    int32 LastVisual = INDEX_NONE;
    void SetPhase(ECartPhase Phase, float At);
    void Cleanup(ECartPhase NextPhase = ECartPhase::Normal);
    void SpawnWave();
    void UpdatePack();
    void Observe(ARPGPlayer& Player);
    void UpdatePlayers();
    void Present();
    void UpdateInvites();
    int32 HelperId(const AGwangchonTask& Task) const;
    AGwangchonTask* FindHelper(int32 Id) const;
    void DrawInvite(AHUD* HUD, APlayerController* PC, float X, float Y, float Scale);
    void Draw(AHUD* HUD, UCanvas* Canvas);
    float Now() const;
};
