#pragma once

#include "CoreMinimal.h"

/** Presentation-only standing turns. The observed pawn yaw is authoritative;
 *  camera yaw, movement input, root motion and replication are never changed. */
enum class ERPGUnarmedTurnInPlace : uint8
{
    Left45, Left90, Left135, Right45, Right90, Right135, Around, Count, None = Count
};

struct FRPGUnarmedTurnInPlaceState
{
    using EPhase = ERPGUnarmedTurnInPlace;
    static constexpr int32 Count = static_cast<int32>(EPhase::Count);
    static constexpr float MaxIdleSpeed = 15.f;
    static constexpr float TurnThreshold = 30.f;
    static constexpr float SampleWindow = .18f;
    static constexpr float SettleSeconds = .05f;

    EPhase Phase = EPhase::None;
    float Elapsed = 0.f;
    float LastYaw = 0.f;
    FVector LastLocation = FVector::ZeroVector;
    float PendingYaw = 0.f;
    float PendingAge = 0.f;
    float QuietSeconds = 0.f;
    bool bInitialized = false;

    bool IsActive() const { return Phase != EPhase::None; }
    void Reset() { *this = {}; }

    static EPhase Select(float Yaw)
    {
        const float Angle = FMath::Abs(Yaw);
        if (Angle >= 157.5f) return EPhase::Around;
        if (Angle >= 112.5f) return Yaw < 0.f ? EPhase::Left135 : EPhase::Right135;
        if (Angle >= 67.5f) return Yaw < 0.f ? EPhase::Left90 : EPhase::Right90;
        return Yaw < 0.f ? EPhase::Left45 : EPhase::Right45;
    }

    void Update(float Yaw, const FVector& Location, float DeltaSeconds, bool bEligible,
        const float (&Durations)[Count])
    {
        if (!bEligible || !FMath::IsFinite(Yaw) || Location.ContainsNaN()
            || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f || DeltaSeconds > .25f)
        {
            Reset();
            return;
        }
        if (bInitialized && FVector::DistSquared(LastLocation, Location) > FMath::Square(50.0))
        {
            Reset(); // Spatial discontinuity is not a stationary turn.
        }
        if (!bInitialized)
        {
            bInitialized = true;
            LastYaw = Yaw;
            LastLocation = Location;
            return;
        }
        const float StepYaw = FMath::FindDeltaAngleDegrees(LastYaw, Yaw);
        LastYaw = Yaw;
        LastLocation = Location;
        if (DeltaSeconds == 0.f) return;

        if (IsActive())
        {
            Elapsed += DeltaSeconds;
            if (Elapsed >= Durations[static_cast<int32>(Phase)])
            {
                Phase = EPhase::None;
            }
            // Consume observed rotation while a turn is playing, without queuing
            // a stale second turn. Further real rotation can trigger a new step.
            return;
        }

        PendingYaw = FMath::Clamp(PendingYaw + StepYaw, -180.f, 180.f);
        if (FMath::Abs(StepYaw) > .25f)
        {
            QuietSeconds = 0.f;
        }
        else
        {
            QuietSeconds += DeltaSeconds;
        }
        if (!FMath::IsNearlyZero(PendingYaw)) PendingAge += DeltaSeconds;
        const float Angle = FMath::Abs(PendingYaw);
        if (Angle >= TurnThreshold && (PendingAge >= SampleWindow ||
            QuietSeconds >= SettleSeconds || Angle >= 157.5f))
        {
            Phase = Select(PendingYaw);
            Elapsed = 0.f;
            ClearPending();
        }
        else if (QuietSeconds >= .15f)
        {
            ClearPending(); // Discard isolated small corrections, not lifetime yaw.
        }
    }

private:
    void ClearPending()
    {
        PendingYaw = PendingAge = QuietSeconds = 0.f;
    }
};