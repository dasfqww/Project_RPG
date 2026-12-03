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
	const float PartialThaw = Weather.SnowCoverAt(104.0);
	TestTrue(TEXT("Thaw begins during the fading snow"), PartialThaw < 1.0f && PartialThaw > 0.9f);
	Weather.Retarget(ERPGSkyWeather::Snow, 3.0f, 104.0, 20.0f);
	TestEqual(TEXT("Reversal retains the partially thawed surface"), Weather.SnowCoverAt(104.0), PartialThaw);
	TestEqual(TEXT("Reversal retains flake intensity"), Weather.SnowAt(104.0), 0.5f);
	Weather.Retarget(ERPGSkyWeather::Overcast, 0.0f, 104.0, 40.0f);
	TestEqual(TEXT("Instant stop only affects precipitation"), Weather.SnowCoverAt(104.0), PartialThaw);
	TestEqual(TEXT("No flakes after instant stop"), Weather.SnowAt(104.0), 0.0f);
	TestEqual(TEXT("Cover eventually melts completely"), Weather.SnowCoverAt(160.0), 0.0f);
	return true;
}
#endif
