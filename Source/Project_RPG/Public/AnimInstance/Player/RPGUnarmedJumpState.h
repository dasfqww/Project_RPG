#pragma once

#include "CoreMinimal.h"

/** Cosmetic unarmed jump presentation. MovementMode, velocity and combat remain authoritative. */
enum class ERPGUnarmedJumpPhase : uint8
{
	TakeoffIdle, TakeoffMoving, AirLoop, LandIdle, LandWalk, LandRun, Count, None = Count
};

struct FRPGUnarmedJumpState
{
	using EPhase = ERPGUnarmedJumpPhase;
	static constexpr int32 Count = static_cast<int32>(EPhase::Count);
	static constexpr float MovingSpeed = 80.f;
	static constexpr float RunSpeed = 280.f;
	static constexpr float TakeoffVerticalSpeed = 80.f;
	static constexpr float MinimumFallSeconds = .10f;

	EPhase Phase = EPhase::None;
	float Elapsed = 0.f;
	float AirborneSeconds = 0.f;
	bool bInitialized = false;
	bool bWasFalling = false;
	bool bObservedTakeoff = false;

	bool IsActive() const { return Phase != EPhase::None; }
	void Reset() { *this = {}; }

	void Update(const FVector& Velocity, float DeltaSeconds, bool bEligible, bool bOnGround,
		bool bFalling, const float (&Durations)[Count])
	{
		if (!bEligible || bOnGround == bFalling || Velocity.ContainsNaN() || !FMath::IsFinite(DeltaSeconds)
			|| DeltaSeconds < 0.f || DeltaSeconds > .25f)
		{
			Reset();
			return;
		}
		const float Speed = Velocity.Size2D();
		if (bFalling)
		{
			if (!bWasFalling)
			{
				// Joining/reinitializing in air or walking off a ledge must not invent a jump launch.
				bObservedTakeoff = bInitialized && Velocity.Z >= TakeoffVerticalSpeed;
				Begin(bObservedTakeoff ? (Speed >= MovingSpeed ? EPhase::TakeoffMoving : EPhase::TakeoffIdle) : EPhase::AirLoop);
				AirborneSeconds = 0.f;
			}
			else if (Phase == EPhase::TakeoffIdle || Phase == EPhase::TakeoffMoving)
			{
				Elapsed += DeltaSeconds;
				if (Elapsed >= Duration(Durations) || Velocity.Z <= 0.f) Begin(EPhase::AirLoop);
			}
			else if (Phase == EPhase::AirLoop)
			{
				Elapsed = FMath::Fmod(Elapsed + DeltaSeconds, Duration(Durations));
			}
			AirborneSeconds = FMath::Min(AirborneSeconds + DeltaSeconds, 10.f);
		}
		else if (bWasFalling)
		{
			// A brief floor/network correction is not necessarily a real landing.
			if (bObservedTakeoff || AirborneSeconds >= MinimumFallSeconds)
			{
				Begin(Speed >= RunSpeed ? EPhase::LandRun : (Speed >= MovingSpeed ? EPhase::LandWalk : EPhase::LandIdle));
			}
			else Begin(EPhase::None);
			AirborneSeconds = 0.f;
			bObservedTakeoff = false;
		}
		else if (IsActive())
		{
			Elapsed += DeltaSeconds;
			if (Elapsed >= Duration(Durations)) Begin(EPhase::None);
		}
		bInitialized = true;
		bWasFalling = bFalling;
	}

private:
	float Duration(const float (&Durations)[Count]) const
	{
		return FMath::Max(Durations[static_cast<int32>(Phase)], .01f);
	}
	void Begin(EPhase Next) { Phase = Next; Elapsed = 0.f; }
};
