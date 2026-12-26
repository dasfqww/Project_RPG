#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RPGRegionTravelComponent.generated.h"

class ARPGRegionGate;
class APlayerController;
class URPGExperienceLoadingScreen;
class UAbilitySystemComponent;
class URPGPlayerNoticeWidget;

UCLASS()
class PROJECT_RPG_API URPGRegionTravelComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URPGRegionTravelComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool IsRegionCharacter(const FString& CharacterId) const;
	bool RequestDungeonEntry();
	bool HasDungeonEntryPermit() const;
	void BeginTransfer(ARPGRegionGate* Source, ACharacter* Character);
	bool HoldForServerTravel(ACharacter& Character);
	bool IsServerTravelPending() const { return bServerPending; }
	void ReleaseServerTravel();
	bool IsClientTravelPending() const { return bManagedRegionWaiting || ClientId != 0; }
	UFUNCTION(Client, Reliable)
	void ClientManagedRegionNotice(const FText& Message);
	/** Level package confirmed for this controller's current pawn. None denotes the persistent region. */
	UFUNCTION(BlueprintPure, BlueprintAuthorityOnly, Category="Region")
	FName GetCurrentRegion() const;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend struct FRPGTownChannelHost;
	UPROPERTY(Replicated)
	FGuid RegionCharacterId;
	FGuid EntryRequest;
	double PermitUntil = 0;
	bool bEntryHeld = false;
	FTimerHandle EntryTimer;
	UFUNCTION(Server, Reliable)
	void ServerHoldDungeonEntry(FGuid Request);
	UFUNCTION(Client, Reliable)
	void ClientDungeonEntryHeld(FGuid Request, bool bAccepted);
	UFUNCTION(Server, Reliable)
	void ServerReleaseDungeonEntry(FGuid Request);
	void ExpireDungeonEntry();
	UFUNCTION(Client, Reliable)
	void ClientSetManagedRegionWaiting(bool bWaiting);
	UFUNCTION(Client, Reliable)
	void ClientPrepare(int32 Id, FName Source, FName Destination);
	UFUNCTION(Server, Reliable)
	void ServerPrepared(int32 Id);
	UFUNCTION(Client, Reliable)
	void ClientFinish(int32 Id, const FText& FailureReason, FVector ArrivalLocation);

	void PollServer();
	void FinishServer(const FText& FailureReason);
	void ShowFailure(const FText& FailureReason);
	URPGPlayerNoticeWidget* GetOrCreateFallbackNotice(APlayerController& Controller);
	void PollClient();
	void ReleaseClient();
	void ReleaseServer();
	void LockServer(ACharacter& Character);

	int32 Serial = 0;
	bool bServerPending = false;
	bool bReady = false;
	double ServerDeadline = 0;
	TWeakObjectPtr<ARPGRegionGate> SourceGate;
	TWeakObjectPtr<ARPGRegionGate> TargetGate;
	TWeakObjectPtr<ACharacter> LockedCharacter;
	TWeakObjectPtr<ACharacter> RegionCharacter;
	FName CurrentRegion;
	TWeakObjectPtr<UAbilitySystemComponent> BlockedAbilities;
	EMovementMode PreviousMode = MOVE_None;
	uint8 PreviousCustomMode = 0;
	FTimerHandle ServerTimer;

	int32 ClientId = 0;
	enum class EClientPhase : uint8 { Preparing, WaitingForServer, WaitingForPawn, Revealing };
	EClientPhase ClientPhase = EClientPhase::Preparing;
	bool bManagedRegionWaiting = false;
	FVector ExpectedLocation = FVector::ZeroVector;
	double ArrivalDeadline = 0;
	FName ClientSource;
	FName ClientTarget;
	FTimerHandle ClientTimer;
	UPROPERTY(Transient)
	TObjectPtr<URPGExperienceLoadingScreen> Screen;
	UPROPERTY(Transient)
	TObjectPtr<URPGPlayerNoticeWidget> FallbackNotice;
	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> InputBlock;
};
