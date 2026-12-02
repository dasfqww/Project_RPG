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
#endif
