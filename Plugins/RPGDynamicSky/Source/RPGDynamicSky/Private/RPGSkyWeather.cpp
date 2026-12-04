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
	return FMath::Lerp(StartSnowAmount, SnowFor(Target, SnowIntensity), BlendAt(ServerSeconds));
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
	const double SteadySnow = SnowFor(Target, SnowIntensity);
	const double SnowSeconds = StartSnowAmount * (Ramp - RampWeightSeconds)
		+ SteadySnow * (RampWeightSeconds + (Elapsed - Ramp));
	// Cap the deposit before thawing so surplus snowfall never delays the melt.
	const double DepositedCover = FMath::Min(1.0, StartSnowCover + SnowSeconds / FMath::Max(1.0f, BuildUpSeconds));
	const double DrySeconds = SteadySnow > 0.0 ? 0.0 : (StartSnowAmount > 0.0f ? Elapsed - Ramp : Elapsed);
	return static_cast<float>(FMath::Max(0.0, DepositedCover - DrySeconds / FMath::Max(1.0f, MeltSeconds)));
}

void FRPGSkyWeatherTransition::Retarget(ERPGSkyWeather Preset, float Seconds, double Now, float NewCoverChangeSeconds, float NewSnowIntensity)
{
	StartSnowCover = SnowCoverAt(Now);
	StartAmount = AmountAt(Now);
	StartRainAmount = RainAt(Now);
	StartSnowAmount = SnowAt(Now);
	StartServerSeconds = Now;
	Target = Preset;
	SnowIntensity = NewSnowIntensity;
	if (Preset == ERPGSkyWeather::Snow)
	{
		BuildUpSeconds = NewCoverChangeSeconds;
	}
	else
	{
		MeltSeconds = NewCoverChangeSeconds;
	}
	const bool bAtTarget = StartAmount == AmountFor(Preset) && StartRainAmount == RainFor(Preset) && StartSnowAmount == SnowFor(Preset, SnowIntensity);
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
