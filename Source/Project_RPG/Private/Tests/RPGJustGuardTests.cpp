#if WITH_DEV_AUTOMATION_TESTS
#include "Component/Combat/RPGJustGuardComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGJustGuardTimingTest,
    "ProjectRPG.Combat.JustGuard.Timing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGJustGuardTimingTest::RunTest(const FString&)
{
    FRPGJustGuardAttempt Guard;
    TestFalse(TEXT("No input means no guard"), Guard.Consume(1.));
    TestTrue(TEXT("First press accepted"), Guard.Press(1.));
    TestFalse(TEXT("Repeated/held press cannot refresh the window"), Guard.Press(1.1));
    TestFalse(TEXT("The server cannot consume time before the press"), Guard.Consume(.99));
    TestTrue(TEXT("A timed impact consumes the press"), Guard.Consume(1.2));
    TestFalse(TEXT("One press cannot cover a second hit"), Guard.Consume(1.21));
    TestTrue(TEXT("Success immediately enables a fresh press"), Guard.Press(1.25));
    TestTrue(TEXT("The second hit independently succeeds"), Guard.Consume(1.3));
    TestTrue(TEXT("Fresh retry"), Guard.Press(1.4));
    TestFalse(TEXT("Early press expires"), Guard.Consume(1.73));
    TestFalse(TEXT("A miss enforces recovery"), Guard.Press(1.8));
    TestTrue(TEXT("Recovery ends"), Guard.Press(2.5));
    Guard.Invalidate();
    TestFalse(TEXT("Avatar/control invalidation revokes accepted input"), Guard.Consume(2.6));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGJustGuardPartyTest,
    "ProjectRPG.Combat.JustGuard.ParticipantIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGJustGuardPartyTest::RunTest(const FString&)
{
    FRPGJustGuardAttempt First, Second;
    TestTrue(TEXT("First player presses"), First.Press(10.));
    TestTrue(TEXT("First player's own impact succeeds"), First.Consume(10.2));
    TestFalse(TEXT("A party member receives the same attack without guarding"), Second.Consume(10.2));
    TestTrue(TEXT("Both press for the subsequent attack"), First.Press(10.3) && Second.Press(10.3));
    TestTrue(TEXT("Second player succeeds independently"), Second.Consume(10.5));
    TestTrue(TEXT("First player's state was not consumed by second"), First.Consume(10.5));
    TestFalse(TEXT("Neither can spend the same press again"), First.Consume(10.51) || Second.Consume(10.51));
    return true;
}
#endif
