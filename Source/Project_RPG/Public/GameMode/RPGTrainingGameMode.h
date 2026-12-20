#pragma once

#include "CoreMinimal.h"
#include "Combat/RPGApprovedHitContext.h"
#include "Component/Progression/RPGTrainingObjectiveComponent.h"
#include "GameMode/RPGGameModeBase.h"
#include "RPGTrainingGameMode.generated.h"

class ARPGPlayer;
class URPGTrainingObjectiveComponent;

/** Personal-practice party gate. Training is the default; derived content only adapts its objective source. */
UCLASS()
class PROJECT_RPG_API ARPGTrainingGameMode : public ARPGGameModeBase
{
	GENERATED_BODY()
public:
	ARPGTrainingGameMode();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	/** Legacy server clear calls must pass the same training gate. */
	virtual void ReportConfiguredDungeonClear() override;

protected:
	struct FPracticeStatus
	{
		bool bActive = false;
		bool bEmpty = false;
		bool bComplete = false;
	};
	virtual const TCHAR* GetPracticeContentId() const;
	virtual UActorComponent* FindPracticeObjectives(ARPGPlayer* Pawn) const;
	virtual FPracticeStatus ReadPracticeStatus(const UActorComponent* Objectives) const;
	virtual void BindPracticeObjectives(UActorComponent* Objectives);
	virtual void UnbindPracticeObjectives(UActorComponent* Objectives);
	/** Called only by the typed server objective delegate, never a client completion RPC. */
	void NotifyPracticeProgressChanged();
	/** The party gate has handed the result to the existing settlement path. */
	bool HasSubmittedPracticeCompletion() const { return bCompletionSubmitted; }

private:
	friend struct FRPGPracticeCompletionTestAccess;
	struct FMemberObservation
	{
		TWeakObjectPtr<ARPGPlayer> Pawn;
		TWeakObjectPtr<UActorComponent> Objectives;
		TWeakObjectPtr<ARPGPlayerState> PlayerState;
		TWeakObjectPtr<AController> Controller;
		FString SessionId, CharacterId, SteamId;
		int64 ConnectionGeneration = 0;
		uint32 RestoreGeneration = 0;
		FRPGApprovedHitContext Lifetime;
		double CompletedAtSeconds = 0.0;
		bool bLastComplete = false;
	};

	bool IsTrainingScopeCurrent(const UHttpWebManager*& OutWeb) const;
	bool IsObservedLifetimeCurrent(const FMemberObservation& Observation) const;
	void CaptureObservedLifetime(FMemberObservation& Observation);
	void RefreshBindings();
	void ReadProgress(bool bFromProgressEvent);
	UFUNCTION()
	void HandleTrainingProgressChanged(const FRPGTrainingObjectiveProgress& Progress);
	UFUNCTION()
	void HandleTrainingSessionUpdated(const FRPGDungeonSession& Session, bool bSuccess);

	TArray<FMemberObservation> Observations;
	TMap<FString, FString> KnownMembers;
	FString KnownSessionId, KnownServerId;
	TWeakObjectPtr<UHttpWebManager> ObservedWeb;
	FTimerHandle TrainingCompletionTimer;
	bool bCompletionSubmitted = false;
	bool bReadingProgress = false;
	bool bTrainingEnding = false;
	bool bHasStartRoster = false;
	bool bRosterConflict = false;
};
