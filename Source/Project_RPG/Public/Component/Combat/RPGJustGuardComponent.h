#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "RPGJustGuardComponent.generated.h"

class UAnimMontage;
class UNiagaraSystem;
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
    UFUNCTION(Server, Reliable)
    void ServerRequestJustGuard();
    UFUNCTION(NetMulticast, Reliable)
    void MulticastGuardSuccess(FVector_NetQuantize ImpactLocation);

    bool CanGuard() const;
    FRPGJustGuardAttempt Attempt;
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
    void BeginProjectileWarning();
    void EndProjectileWarning();

    UFUNCTION(BlueprintPure, Category="Combat|Just Guard")
    bool HasGuardWarning() const { return State.bActive; }
    const FRPGJustGuardTelegraphState& GetWarning() const { return State; }
    /** Local estimate of remaining time when a fresh press is expected to arrive. */
    double GetLocalInputArrivalRemaining(const APlayerController* Controller) const;

private:
    void UpdateMeleeWarning();
    void UpdateMarker();
    void ClearWarning();

    UPROPERTY(EditDefaultsOnly, Category="Combat|Just Guard") bool bAllowProjectileGuard = true;
    UPROPERTY(Replicated) FRPGJustGuardTelegraphState State;
    UPROPERTY(Transient) TObjectPtr<UTextRenderComponent> Marker;
    TWeakObjectPtr<UAnimMontage> AnnouncedMontage;
    int32 AnnouncedInstance = INDEX_NONE;
    int32 AnnouncedNotify = INDEX_NONE;
    float LastMontagePosition = -1.f;
    double AnnouncedAt = 0.;
};
