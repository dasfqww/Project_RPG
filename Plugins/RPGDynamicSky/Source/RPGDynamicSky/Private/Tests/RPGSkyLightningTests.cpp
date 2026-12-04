#include "RPGSkyLightningComponent.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkyLightningTimingTest, "RPG.DynamicSky.LightningTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkyLightningTimingTest::RunTest(const FString& Parameters)
{
	FRPGSkyLightningStrike Strike;
	TestEqual(TEXT("An uninitialized strike produces no light"), Strike.FlashAt(-0.95), 0.0f);
	Strike.ServerSeconds = 100.0;
	TestEqual(TEXT("Clients can receive an upcoming flash without showing it early"), Strike.FlashAt(99.9), 0.0f);
	TestEqual(TEXT("Main flash reaches its peak"), Strike.FlashAt(100.05), 1.0f);
	TestTrue(TEXT("The return stroke is dimmer"), Strike.FlashAt(100.21) > 0.3f && Strike.FlashAt(100.21) < 0.5f);
	TestEqual(TEXT("Joining after the flash gives the original lighting"), Strike.FlashAt(100.6), 0.0f);
	TestEqual(TEXT("343 m of sound travel takes one world second"), Strike.ThunderArrival(34300.0), 101.0);
	TestEqual(TEXT("One flash can reach a second listener two seconds later"), Strike.ThunderArrival(102900.0), 103.0);
	TestTrue(TEXT("History covers the farthest audible wavefront"), Strike.ThunderArrival(Strike.HearingRadius) < Strike.ServerSeconds + Strike.Lifetime);
	return true;
}
#endif
