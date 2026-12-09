#pragma once

#include "Components/ActorComponent.h"
#include "RPGBossGrabHold.generated.h"

class ACharacter;
class AHUD;
class UCanvas;
class UAnimMontage;

USTRUCT()
struct FRPGBossGrabState
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<ACharacter> Boss;
	UPROPERTY() uint32 Sequence = 0;
	UPROPERTY() double StartTime = 0;
	UPROPERTY() double Deadline = 0;
	UPROPERTY() bool bAttempted = false;
	UPROPERTY() bool bExtended = false;
};

/** One grab per player. The owning connection can only request one resist on the current hold. */
UCLASS()
class PROJECT_RPG_API URPGBossGrabHold : public UActorComponent
{
	GENERATED_BODY()
public:
	URPGBossGrabHold();
	bool BeginHold(ACharacter& Boss);
	void Release(uint32 Sequence, bool bDropAtBlade = false);
	bool IsHeld() const { return State.StartTime < State.Deadline; }
	const FRPGBossGrabState& GetState() const { return State; }
	void RequestResist();
	double GetPresentationElapsed() const;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;

	static constexpr double HoldSeconds = 3.0;
	static constexpr double ResistStart = 0.85;
	static constexpr double ResistEnd = 1.75;
	static constexpr double BonusSeconds = 1.25;
	static const FName WeaponBone;
	static FVector GetBladePoint(const ACharacter& Boss, float Fraction);
private:
	UPROPERTY(ReplicatedUsing=OnRep_State) FRPGBossGrabState State;
	UPROPERTY() TObjectPtr<UAnimMontage> HeldPose;
	TWeakObjectPtr<class UAnimInstance> PoseInstance;
	int32 PoseId = INDEX_NONE;
	uint32 PresentedSequence = 0;
	uint32 RequestedSequence = 0;
	bool bLocalMovementDisabled = false;
	FTransform ReleaseTransform;
	FGuid MovementAuthorization;
	FDelegateHandle HUDHandle;
	bool bOwnsMovement = false;
	double LocalHoldObservedAt = 0.;
	UFUNCTION() void OnRep_State();
	UFUNCTION(Server, Reliable) void ServerResist(uint32 Sequence);
	void DrawPrompt(AHUD* HUD, UCanvas* Canvas);
	void StopPresentation();
};

