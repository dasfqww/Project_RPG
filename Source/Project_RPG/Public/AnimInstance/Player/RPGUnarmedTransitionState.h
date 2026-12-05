#pragma once

#include "CoreMinimal.h"

/** Cosmetic ground-locomotion transitions. No input, movement or gameplay authority. */
enum class ERPGUnarmedTransition : uint8
{
	Start, Stop, TurnLeft, TurnRight, TurnAround, Count, None = Count
};

struct FRPGUnarmedTransitionState
{
	static constexpr int32 Count = static_cast<int32>(ERPGUnarmedTransition::Count);
	static constexpr float EnterSpeed = 35.f;
	static constexpr float ExitSpeed = 15.f;
	static constexpr float TurnMinSpeed = 120.f;
	static constexpr float TurnWindow = .24f;
	static constexpr float TurnThreshold = 60.f;

	ERPGUnarmedTransition Phase = ERPGUnarmedTransition::None;
	float Elapsed = 0.f;
	float HeadingAnchor = 0.f;
	float HeadingAge = 0.f;
	bool bInitialized = false;
	bool bMoving = false;

	void Reset() { *this = {}; }

	void Update(const FVector& Velocity, float DeltaSeconds, bool bEligible, const float (&Durations)[Count])
	{
		if (!bEligible || Velocity.ContainsNaN() || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f || DeltaSeconds > .25f)
		{
			Reset();
			return;
		}
		const float Speed = Velocity.Size2D();
		const bool bNextMoving = Speed >= (bMoving ? ExitSpeed : EnterSpeed);
		const float Heading = Speed >= ExitSpeed ? FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X)) : HeadingAnchor;
		if (!bInitialized)
		{
			bInitialized = true;
			bMoving = bNextMoving;
			HeadingAnchor = Heading;
			return; // Spawning/returning to locomotion while moving is not a new start.
		}
		if (Phase != ERPGUnarmedTransition::None)
		{
			Elapsed += DeltaSeconds;
			if (Elapsed >= Durations[static_cast<int32>(Phase)])
			{
				Phase = ERPGUnarmedTransition::None;
				HeadingAnchor = Heading;
				HeadingAge = 0.f;
			}
		}
		if (bMoving != bNextMoving)
		{
			Begin(bNextMoving ? ERPGUnarmedTransition::Start : ERPGUnarmedTransition::Stop, Heading);
		}
		else if (bNextMoving && Phase == ERPGUnarmedTransition::None && Speed >= TurnMinSpeed)
		{
			const float Turn = FMath::FindDeltaAngleDegrees(HeadingAnchor, Heading);
			HeadingAge += DeltaSeconds;
			if (FMath::Abs(Turn) >= TurnThreshold)
			{
				Begin(FMath::Abs(Turn) >= 135.f ? ERPGUnarmedTransition::TurnAround :
					(Turn < 0.f ? ERPGUnarmedTransition::TurnLeft : ERPGUnarmedTransition::TurnRight), Heading);
			}
			else if (HeadingAge >= TurnWindow)
			{
				HeadingAnchor = Heading;
				HeadingAge = 0.f;
			}
		}
		else
		{
			HeadingAnchor = Heading;
			HeadingAge = 0.f;
		}
		bMoving = bNextMoving;
	}

private:
	void Begin(ERPGUnarmedTransition Next, float Heading)
	{
		Phase = Next;
		Elapsed = 0.f;
		HeadingAnchor = Heading;
		HeadingAge = 0.f;
	}
};
