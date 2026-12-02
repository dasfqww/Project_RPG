#include "RPGSkyWeather.h"

float FRPGSkyWeatherTransition::AmountAt(double ServerSeconds) const
{
	return FMath::Lerp(StartAmount, AmountFor(Target), BlendAt(ServerSeconds));
}

float FRPGSkyWeatherTransition::RainAt(double ServerSeconds) const
{
	return FMath::Lerp(StartRainAmount, RainFor(Target), BlendAt(ServerSeconds));
}

float FRPGSkyWeatherTransition::BlendAt(double ServerSeconds) const
{
	if (!IsActiveAt(ServerSeconds))
	{
		return 1.0f;
	}

	const float Progress = static_cast<float>((ServerSeconds - StartServerSeconds) / DurationSeconds);
	return FMath::SmoothStep(0.0f, 1.0f, Progress);
}

bool FRPGSkyWeatherTransition::IsActiveAt(double ServerSeconds) const
{
	return DurationSeconds > 0.0f && ServerSeconds < StartServerSeconds + DurationSeconds;
}
