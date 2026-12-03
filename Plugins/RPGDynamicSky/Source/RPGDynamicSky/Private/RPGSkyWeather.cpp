#include "RPGSkyWeather.h"

float FRPGSkyWeatherTransition::AmountAt(double ServerSeconds) const
{
	return FMath::Lerp(StartAmount, AmountFor(Target), BlendAt(ServerSeconds));
}

float FRPGSkyWeatherTransition::RainAt(double ServerSeconds) const
{
	return FMath::Lerp(StartRainAmount, RainFor(Target), BlendAt(ServerSeconds));
}

float FRPGSkyWeatherTransition::SnowAt(double ServerSeconds) const
{
	return FMath::Lerp(StartSnowAmount, SnowFor(Target), BlendAt(ServerSeconds));
}

float FRPGSkyWeatherTransition::SnowCoverAt(double ServerSeconds) const
{
	if (StartServerSeconds < 0.0)
	{
		return 0.0f;
	}
	const double Elapsed = FMath::Max(0.0, ServerSeconds - StartServerSeconds);
	const double Ramp = FMath::Min<double>(Elapsed, DurationSeconds);
	const double U = DurationSeconds > 0.0f ? Ramp / DurationSeconds : 0.0;
	// Integral of smoothstep(u) over the ramp, followed by constant precipitation.
	const double RampWeightSeconds = Ramp * U * U * (1.0 - 0.5 * U);
	const double SnowSeconds = StartSnowAmount * (Ramp - RampWeightSeconds)
		+ SnowFor(Target) * (RampWeightSeconds + (Elapsed - Ramp));
	const double Change = Target == ERPGSkyWeather::Snow ? SnowSeconds : -(Elapsed - SnowSeconds);
	return static_cast<float>(FMath::Clamp(StartSnowCover + Change / FMath::Max(1.0f, CoverChangeSeconds), 0.0, 1.0));
}

void FRPGSkyWeatherTransition::Retarget(ERPGSkyWeather Preset, float Seconds, double Now, float NewCoverChangeSeconds)
{
	StartSnowCover = SnowCoverAt(Now);
	StartAmount = AmountAt(Now);
	StartRainAmount = RainAt(Now);
	StartSnowAmount = SnowAt(Now);
	StartServerSeconds = Now;
	Target = Preset;
	CoverChangeSeconds = NewCoverChangeSeconds;
	const bool bAtTarget = StartAmount == AmountFor(Preset) && StartRainAmount == RainFor(Preset) && StartSnowAmount == SnowFor(Preset);
	DurationSeconds = bAtTarget ? 0.0f : Seconds;
}

void FRPGSkyWeatherTransition::Finish()
{
	const double End = StartServerSeconds + DurationSeconds;
	StartSnowCover = SnowCoverAt(End);
	StartServerSeconds = End;
	DurationSeconds = 0.0f;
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
