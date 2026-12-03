#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Engine/TimerHandle.h"
#include "RPGJustGuardComponent.generated.h"

class UAnimMontage;
class UAudioComponent;
class UMaterialBillboardComponent;
class UMaterialInterface;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class UTextRenderComponent;
class APawn;
class AController;
class APlayerController;

/** One fresh press admits at most one impact; time is always the server's clock. */
struct PROJECT_RPG_API FRPGJustGuardAttempt
{
    static constexpr double Window = .32;
    static constexpr double MissRecovery = .75;
    static constexpr double MinimumPressInterval = .06;

    bool Press(double Now);
    bool Consume(double Now);
    void Invalidate() { bArmed = false; }
    bool IsArmed(double Now) const { return bArmed && Now >= PressedAt && Now <= PressedAt + Window; }

private:
    double PressedAt = -1000.;
    double NextPressAt = -1000.;
    bool bArmed = false;
};

/** Monotonic press identity, not an authority token or a client timestamp. */
struct PROJECT_RPG_API FRPGJustGuardRequestSequence
{
    // Register every new edge before gameplay eligibility checks. A rejected
    // edge's delayed copy must not become a newly accepted attempt.
    bool Accept(uint32 Sequence);
    void Reset() { Latest = 0; }
private:
    uint32 Latest = 0;
};

/** Presentation only. Never contributes time or eligibility to server adjudication. */
struct PROJECT_RPG_API FRPGJustGuardPresentationTiming
{
    static constexpr double MaxAdvanceSeconds = .18;
    static double InputArrivalLead(double RoundTripPingMs);
    static double InputArrivalRemaining(double ImpactServerTime, double EstimatedServerNow, double RoundTripPingMs);
};

DECLARE_MULTICAST_DELEGATE(FRPGJustGuardConfirmed);

/** Shared defender component, present regardless of equipped weapon or class. */
UCLASS(ClassGroup=(Combat))
class PROJECT_RPG_API URPGJustGuardComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    URPGJustGuardComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UFUNCTION(BlueprintCallable, Category="Combat|Just Guard")
    void RequestJustGuard();

    /** Native authoritative hit dispatch only. Call before damage and ALL reaction effects. */
    bool TryConsumeGuard(APawn& Attacker, const AActor& Threat);

    /** Successful server adjudication, observed once locally on each relevant peer. */
    FRPGJustGuardConfirmed OnGuardConfirmed;

private:
    UFUNCTION(Server, Unreliable)
    void ServerRequestJustGuard(uint32 Sequence, uint32 RecoveryRevision);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastGuardSuccess(FVector_NetQuantize ImpactLocation);

    bool CanGuard() const;
    void RepeatGuardRequest(uint32 Sequence, uint32 RecoveryRevision, uint8 CopiesRemaining);
    void CancelPendingRetries();

    FRPGJustGuardAttempt Attempt;
    FRPGJustGuardRequestSequence ReceivedRequests;
    TWeakObjectPtr<AController> RequestController;
    TWeakObjectPtr<AController> LocalRequestController;
    uint32 LocalSequence = 0;
    FTimerHandle RetryTimer;
    uint64 LastLocalSendFrame = 0;
    double LocalPressTime = 0.;
    TWeakObjectPtr<AController> PressController;
    uint32 PressRecoveryRevision = 0;

    // Existing clean upper-body presentation; override per avatar without changing adjudication.
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard")
    TSoftObjectPtr<UAnimMontage> SuccessMontage;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard")
    TSoftObjectPtr<UNiagaraSystem> SuccessEffect;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard")
    TSoftObjectPtr<USoundBase> SuccessSound;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> LoadedMontage;
    UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> LoadedEffect;
    UPROPERTY(Transient) TObjectPtr<USoundBase> LoadedSound;
};

USTRUCT()
struct FRPGJustGuardTelegraphState
{
    GENERATED_BODY()
    UPROPERTY() bool bActive = false;
    UPROPERTY() bool bProjectile = false;
    UPROPERTY() uint32 Serial = 0;
    UPROPERTY() double ImpactServerTime = 0.;
    UPROPERTY() double EndServerTime = 0.;
};

/**
 * Shared threat presentation. NPCs discover authored weapon-overlap notify windows;
 * hostile projectiles explicitly announce their flight. Never consumed by a defender.
 */
UCLASS(ClassGroup=(Combat))
class PROJECT_RPG_API URPGJustGuardTelegraphComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    URPGJustGuardTelegraphComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    /** Only valid for the current, previously announced collision window/flight. */
    bool IsGuardableImpact() const;
    void BeginProjectileWarning(bool bReplicatedFlight);
    void EndProjectileWarning();

    UFUNCTION(BlueprintPure, Category="Combat|Just Guard")
    bool HasGuardWarning() const { return State.bActive; }
    const FRPGJustGuardTelegraphState& GetWarning() const { return State; }
    /** Local estimate of remaining time when a fresh press is expected to arrive. */
    double GetLocalInputArrivalRemaining(const APlayerController* Controller) const;

private:
    struct FLocalCastCue
    {
        TWeakObjectPtr<UMaterialBillboardComponent> Ring;
        TWeakObjectPtr<UAudioComponent> Sound;
        void Stop() const;
    };
    FLocalCastCue PlayCastCue(FName Threat, uint32 Serial);
    UFUNCTION(NetMulticast, Reliable)
    void MulticastProjectileCast(uint32 CastSerial, double EndServerTime);
    void UpdateMeleeWarning();
    void UpdateMarker();
    void UpdateCastCue(double Now);
    void StopCastCue();
    void ClearWarning();

    /** Short burst at the caster. Configure these assets on the NPC's telegraph component. */
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard|Cast Cue") TSoftObjectPtr<UMaterialInterface> CastEffectMaterial;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard|Cast Cue") TSoftObjectPtr<USoundBase> CastSound;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LoadedCastMaterial;
    UPROPERTY(Transient) TObjectPtr<USoundBase> LoadedCastSound;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> CastAttenuation;
    TOptional<uint32> PresentedCastSerial;
    FLocalCastCue MeleeCue;
    uint32 NextProjectileCastSerial = 0;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard") bool bAllowProjectileGuard = true;
    UPROPERTY(Replicated) FRPGJustGuardTelegraphState State;
    UPROPERTY(Transient) TObjectPtr<UTextRenderComponent> Marker;
    TWeakObjectPtr<UAnimMontage> AnnouncedMontage;
    int32 AnnouncedInstance = INDEX_NONE;
    int32 AnnouncedNotify = INDEX_NONE;
    float LastMontagePosition = -1.f;
    double AnnouncedAt = 0.;
};
