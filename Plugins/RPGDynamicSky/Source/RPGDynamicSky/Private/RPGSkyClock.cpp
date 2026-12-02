#include "RPGSkyClock.h"

double FRPGSkyClock::WrapHours(double Hours)
{
	const double Remainder = FMath::Fmod(Hours, 24.0);
	return Remainder < 0.0 ? Remainder + 24.0 : Remainder;
}

double FRPGSkyClock::HourAt(double ServerSeconds) const
{
	if (CycleSeconds <= 0.0 || ServerSeconds <= AnchorServerSeconds)
	{
		return AnchorHour;
	}

	const double ElapsedInCycle = FMath::Fmod(ServerSeconds - AnchorServerSeconds, CycleSeconds);
	return WrapHours(AnchorHour + (ElapsedInCycle / CycleSeconds) * 24.0);
}
