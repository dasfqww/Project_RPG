#include "RPGSkyWeather.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkyWeatherTest, "RPG.DynamicSky.WeatherTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkyWeatherTest::RunTest(const FString& Parameters)
{
	FRPGSkyWeatherTransition Weather;
	Weather.StartServerSeconds = 10.0;
	Weather.DurationSeconds = 8.0f;
	Weather.Target = ERPGSkyWeather::Overcast;
	TestEqual(TEXT("Before synchronized start"), Weather.AmountAt(9.0), 0.0f);
	TestEqual(TEXT("Joining halfway through"), Weather.AmountAt(14.0), 0.5f);
	TestEqual(TEXT("Joining after completion"), Weather.AmountAt(120.0), 1.0f);
	TestFalse(TEXT("No further updates at endpoint"), Weather.IsActiveAt(18.0));
	Weather.StartAmount = Weather.AmountAt(12.0);
	Weather.StartServerSeconds = 12.0;
	Weather.Target = ERPGSkyWeather::Clear;
	TestEqual(TEXT("Reverse without popping"), Weather.AmountAt(12.0), 0.15625f);
	TestEqual(TEXT("Halfway back"), Weather.AmountAt(16.0), 0.078125f);
	Weather.DurationSeconds = 0.0f;
	TestEqual(TEXT("Immediate change"), Weather.AmountAt(12.0), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkyRainTest, "RPG.DynamicSky.RainTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkyRainTest::RunTest(const FString& Parameters)
{
	FRPGSkyWeatherTransition Weather;
	Weather.StartAmount = 1.0f;
	Weather.StartServerSeconds = 20.0;
	Weather.DurationSeconds = 10.0f;
	Weather.Target = ERPGSkyWeather::Rain;
	TestEqual(TEXT("Overcast stays overcast as rain starts"), Weather.AmountAt(25.0), 1.0f);
	TestEqual(TEXT("Dry before start"), Weather.RainAt(18.0), 0.0f);
	TestEqual(TEXT("Late join during rainfall"), Weather.RainAt(25.0), 0.5f);
	TestEqual(TEXT("Full rain at completion"), Weather.RainAt(31.0), 1.0f);
	Weather.StartRainAmount = Weather.RainAt(25.0);
	Weather.StartServerSeconds = 25.0;
	Weather.Target = ERPGSkyWeather::Overcast;
	TestEqual(TEXT("Retarget begins at current rainfall"), Weather.RainAt(25.0), 0.5f);
	TestEqual(TEXT("Rain eases out without clearing clouds"), Weather.RainAt(30.0), 0.25f);
	TestEqual(TEXT("Clouds remain after rain"), Weather.AmountAt(35.0), 1.0f);
	TestEqual(TEXT("Dry once settled"), Weather.RainAt(35.0), 0.0f);
	Weather.DurationSeconds = 0.0f;
	Weather.Target = ERPGSkyWeather::Rain;
	TestEqual(TEXT("Instant rain"), Weather.RainAt(25.0), 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkySnowTest, "RPG.DynamicSky.SnowAccumulation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkySnowTest::RunTest(const FString& Parameters)
{
	FRPGSkyWeatherTransition Weather;
	Weather.StartServerSeconds = 10.0;
	Weather.Retarget(ERPGSkyWeather::Snow, 8.0f, 10.0, 20.0f);
	TestEqual(TEXT("Bare ground before snowfall"), Weather.SnowCoverAt(9.0), 0.0f);
	TestEqual(TEXT("Late join samples falling snow"), Weather.SnowAt(14.0), 0.5f);
	TestEqual(TEXT("Only fallen snow contributes to cover"), Weather.SnowCoverAt(14.0), 0.0375f);
	TestEqual(TEXT("Snow arrives under clouds"), Weather.AmountAt(18.0), 1.0f);
	TestEqual(TEXT("Snow has no rain"), Weather.RainAt(18.0), 0.0f);
	const float DelayedSample = Weather.SnowCoverAt(26.0);
	Weather.Finish();
	TestEqual(TEXT("Settlement keeps the same late-join cover"), Weather.SnowCoverAt(26.0), DelayedSample);
	TestEqual(TEXT("Accumulation continues after skies settle"), DelayedSample, 0.6f);
	TestEqual(TEXT("Snow saturates"), Weather.SnowCoverAt(100.0), 1.0f);
	Weather.Retarget(ERPGSkyWeather::Rain, 8.0f, 100.0, 40.0f);
	TestEqual(TEXT("Full cover remains when leaving snow"), Weather.SnowCoverAt(100.0), 1.0f);
	TestEqual(TEXT("Rain and snow crossfade"), Weather.RainAt(104.0), Weather.SnowAt(104.0));
	const float CoverAtReversal = Weather.SnowCoverAt(104.0);
	TestEqual(TEXT("A full layer stays capped while the last snow falls"), CoverAtReversal, 1.0f);
	TestEqual(TEXT("Surplus snow does not delay the thaw"), Weather.SnowCoverAt(112.0), 0.9f);
	Weather.Retarget(ERPGSkyWeather::Snow, 3.0f, 104.0, 20.0f);
	TestEqual(TEXT("Reversal retains the surface"), Weather.SnowCoverAt(104.0), CoverAtReversal);
	TestEqual(TEXT("Reversal retains flake intensity"), Weather.SnowAt(104.0), 0.5f);
	Weather.Retarget(ERPGSkyWeather::Overcast, 0.0f, 104.0, 40.0f);
	TestEqual(TEXT("Instant stop only affects precipitation"), Weather.SnowCoverAt(104.0), CoverAtReversal);
	TestEqual(TEXT("No flakes after instant stop"), Weather.SnowAt(104.0), 0.0f);
	TestEqual(TEXT("Cover eventually melts completely"), Weather.SnowCoverAt(160.0), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSnowIntensityTest, "RPG.DynamicSky.ProportionalSnowfall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSnowIntensityTest::RunTest(const FString& Parameters)
{
	for (float Intensity : {0.25f, 0.5f, 1.0f})
	{
		FRPGSkyWeatherTransition Snow;
		Snow.Retarget(ERPGSkyWeather::Snow, 0.0f, 0.0, 60.0f, Intensity);
		TestEqual(TEXT("Steady intensity sets the accumulation rate"), Snow.SnowCoverAt(30.0), 0.5f * Intensity);
	}

	FRPGSkyWeatherTransition Snow;
	Snow.Retarget(ERPGSkyWeather::Snow, 0.0f, 0.0, 64.0f, 0.25f);
	Snow.Retarget(ERPGSkyWeather::Snow, 8.0f, 16.0, 64.0f, 0.75f);
	TestEqual(TEXT("Changing strength keeps old deposits"), Snow.SnowCoverAt(16.0), 0.0625f);
	TestEqual(TEXT("Light to heavy passes through half strength"), Snow.SnowAt(20.0), 0.5f);
	TestEqual(TEXT("Late join includes the partial ramp"), Snow.SnowCoverAt(20.0), 0.083984375f);
	Snow.Finish();
	TestEqual(TEXT("New steady rate continues after the transition"), Snow.SnowCoverAt(40.0), 0.3125f);
	Snow.Retarget(ERPGSkyWeather::Snow, 0.0f, 40.0, 64.0f, 0.25f);
	TestEqual(TEXT("Lighter snow still accumulates"), Snow.SnowCoverAt(48.0), 0.34375f);
	Snow.Retarget(ERPGSkyWeather::Overcast, 8.0f, 48.0, 128.0f);
	TestEqual(TEXT("Last falling flakes contribute before thaw"), Snow.SnowCoverAt(56.0), 0.359375f);
	const float LateThaw = Snow.SnowCoverAt(64.0);
	Snow.Finish();
	TestEqual(TEXT("Late join after stopping keeps the same cover"), Snow.SnowCoverAt(64.0), LateThaw);
	TestEqual(TEXT("Thaw uses the dry-weather rate"), LateThaw, 0.296875f);
	Snow.Retarget(ERPGSkyWeather::Clear, 8.0f, 64.0, 128.0f);
	TestEqual(TEXT("Dry cloud transitions continue melting"), Snow.SnowCoverAt(68.0), 0.265625f);
	return true;
}
#endif
