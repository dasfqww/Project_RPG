#include "RPGSkyClock.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkyClockTest, "RPG.DynamicSky.Clock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkyClockTest::RunTest(const FString& Parameters)
{
	FRPGSkyClock Clock;
	Clock.AnchorHour = 23.0;
	Clock.AnchorServerSeconds = 100.0;
	Clock.CycleSeconds = 240.0;
	TestEqual(TEXT("Clock sample ahead of client time"), Clock.HourAt(99.0), 23.0);
	TestEqual(TEXT("Midnight"), Clock.HourAt(110.0), 0.0);
	TestEqual(TEXT("Late join after multiple cycles"), Clock.HourAt(605.0), 1.5);
	TestEqual(TEXT("Negative input wraps to prior evening"), FRPGSkyClock::WrapHours(-1.0), 23.0);
	TestEqual(TEXT("End of day equals midnight"), FRPGSkyClock::WrapHours(24.0), 0.0);
	Clock.AnchorHour = Clock.HourAt(605.0);
	Clock.AnchorServerSeconds = 605.0;
	Clock.CycleSeconds = 0.0;
	TestEqual(TEXT("Frozen time survives late join"), Clock.HourAt(2000.0), 1.5);
	return true;
}
#endif
