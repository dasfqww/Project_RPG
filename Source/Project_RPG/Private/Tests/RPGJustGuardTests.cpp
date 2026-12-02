#if WITH_DEV_AUTOMATION_TESTS
#include "Component/Combat/RPGJustGuardComponent.h"
#include "Misc/AutomationTest.h"
#include <limits>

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGJustGuardCueTimingTest,
    "ProjectRPG.Combat.JustGuard.PresentationLatency", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGJustGuardCueTimingTest::RunTest(const FString&)
{
    using Timing = FRPGJustGuardPresentationTiming;
    TestTrue(TEXT("Local/standalone timing unchanged"), FMath::IsNearlyEqual(Timing::InputArrivalRemaining(10., 9.6, 0.), .4));
    TestTrue(TEXT("50ms RTT advances a local cue by 50ms"), FMath::IsNearlyEqual(Timing::InputArrivalLead(50.), .05));
    TestTrue(TEXT("100ms RTT advances a local cue by 100ms"), FMath::IsNearlyEqual(Timing::InputArrivalLead(100.), .1));
    TestTrue(TEXT("200ms RTT is bounded"), FMath::IsNearlyEqual(Timing::InputArrivalLead(200.), .18));
    TestTrue(TEXT("Stale high ping cannot over-advance cue"), FMath::IsNearlyEqual(Timing::InputArrivalLead(1000.), .18));
    TestEqual(TEXT("Negative estimates do not delay a cue"), Timing::InputArrivalLead(-10.), 0.);
    TestEqual(TEXT("Nonfinite estimates are ignored"), Timing::InputArrivalLead(std::numeric_limits<double>::quiet_NaN()), 0.);
    FRPGJustGuardAttempt Guard;
    TestTrue(TEXT("Server still uses receipt time"), Guard.Press(10.01));
    TestFalse(TEXT("No retroactive protection for a late receipt"), Guard.Consume(10.));
    TestTrue(TEXT("Future impact within the unchanged window is valid"), Guard.Consume(10.2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGJustGuardDeliveryTest,
    "ProjectRPG.Combat.JustGuard.DuplicateDelivery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGJustGuardDeliveryTest::RunTest(const FString&)
{
    FRPGJustGuardRequestSequence Sequence;
    FRPGJustGuardAttempt Guard;
    TestFalse(TEXT("Zero is never a valid request"), Sequence.Accept(0));
    TestTrue(TEXT("First copy may arrive on any of the redundant sends"), Sequence.Accept(41));
    TestTrue(TEXT("First valid edge arms the unchanged server window"), Guard.Press(1.));
    TestFalse(TEXT("A second copy cannot refresh an armed request"), Sequence.Accept(41));
    TestTrue(TEXT("Exactly one hit consumes the edge"), Guard.Consume(1.2));
    TestFalse(TEXT("A copy arriving after success cannot re-arm"), Sequence.Accept(41));
    TestFalse(TEXT("No second impact using the old edge"), Guard.Consume(1.21));
    TestTrue(TEXT("Fresh edge accepted immediately after success"), Sequence.Accept(42));
    TestTrue(TEXT("Fresh attempt is allowed"), Guard.Press(1.25));
    TestFalse(TEXT("A delayed old packet is not a new press"), Sequence.Accept(41));
    TestTrue(TEXT("A new edge's identity is consumed even if gameplay rejects it"), Sequence.Accept(43));
    TestFalse(TEXT("Cooldown rejects the new edge"), Guard.Press(1.26));
    TestFalse(TEXT("Its delayed copy cannot retry after the cooldown"), Sequence.Accept(43));
    TestFalse(TEXT("Attempt still expires at the original time"), Guard.Consume(1.58));
    Sequence.Reset();
    TestTrue(TEXT("New request context starts at any nonzero sequence"), Sequence.Accept(MAX_uint32));
    TestTrue(TEXT("Forward wrap skips zero"), Sequence.Accept(1));
    TestFalse(TEXT("Pre-wrap packet remains stale"), Sequence.Accept(MAX_uint32));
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
