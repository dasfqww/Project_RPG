#include "RPGSkyWeather.h"

float FRPGSkyWeatherTransition::AmountAt(double ServerSeconds) const
{
	if (!IsActiveAt(ServerSeconds))
	{
		return AmountFor(Target);
	}

	const float Progress = static_cast<float>((ServerSeconds - StartServerSeconds) / DurationSeconds);
	return FMath::Lerp(StartAmount, AmountFor(Target), FMath::SmoothStep(0.0f, 1.0f, Progress));
}

bool FRPGSkyWeatherTransition::IsActiveAt(double ServerSeconds) const
{
	return DurationSeconds > 0.0f && ServerSeconds < StartServerSeconds + DurationSeconds;
}
