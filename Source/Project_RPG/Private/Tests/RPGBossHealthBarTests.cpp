#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Content/RPGBossHealthBar.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossDefinition.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Tests/RPGBossTestFixture.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBossBarsTest, "ProjectRPG.UI.BossHealth.Boundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBossBarsTest::RunTest(const FString&)
{
	using FBars = FRPGBossHealthBars;
	const auto Partial = FBars::Calculate(14450000.f, 20000000.f, 300);
	TestEqual(TEXT("Partially filled bar counted"), Partial.Remaining, 217);
	TestTrue(TEXT("Current bar fill"), FMath::IsNearlyEqual(Partial.Fill, .75f, .0001f));
	TestEqual(TEXT("One hit may skip twelve bars"), Partial.Remaining - FBars::Calculate(13650000.f, 20000000.f, 300).Remaining, 12);
	TestEqual(TEXT("Fractional max HP"), FBars::Calculate(499.5f, 499.5f, 30).Remaining, 30);
	TestEqual(TEXT("Clamp overheal"), FBars::Calculate(501.f, 499.5f, 30).Remaining, 30);
	TestEqual(TEXT("Last sliver"), FBars::Calculate(.001f, 499.5f, 30).Remaining, 1);
	TestEqual(TEXT("Death"), FBars::Calculate(0.f, 500.f, 30).Remaining, 0);
	TestEqual(TEXT("Uninitialized HP"), FBars::Calculate(1.f, 0.f, 30).Remaining, 0);
	TestEqual(TEXT("Uninitialized scale"), FBars::Calculate(1.f, 100.f, 0).Remaining, 0);

	for (int32 Count : {1, 30, 100, 300, 999})
	{
		for (int32 Index = 1; Index <= Count; ++Index)
		{
			const auto Exact = FBars::Calculate(Index, Count, Count);
			if (Exact.Remaining != Index || Exact.Fill != 1.f ||
				FBars::Calculate(Index-.01f, Count, Count).Remaining != Index ||
				(Index < Count && FBars::Calculate(Index+.01f, Count, Count).Remaining != Index+1))
			{
				AddError(FString::Printf(TEXT("Wrong HUD boundary at %d/%d"), Index, Count));
				return false;
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBossBarPhaseTest, "ProjectRPG.UI.BossHealth.Phases",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBossBarPhaseTest::RunTest(const FString&)
{
	auto* Definition = ARPGBossTestPawn::MakeDefinition(GetTransientPackage());
	FText Error;
	TestEqual(TEXT("Existing boss scale"), Definition->HealthBarCount, 30);
	Definition->HealthBarCount = 300;
	Definition->Phases[1].HealthBarThreshold = 100;
	TestTrue(TEXT("Mixed thresholds"), Definition->ValidateDefinition(Error));
	TestEqual(TEXT("Bar threshold takes precedence over legacy 70 percent"), Definition->ResolvePhase(.69f, 0), 0);
	TestEqual(TEXT("Exact bar boundary"), Definition->ResolvePhase(1.f/3.f, 0), 1);
	TestEqual(TEXT("Burst crosses both automatic phases"), Definition->ResolvePhase(.25f, 0), 2);
	Definition->Phases[2].bRequiresExplicitTransition = true;
	TestEqual(TEXT("Explicit objective still gates burst"), Definition->ResolvePhase(.25f, 0), 1);
	Definition->Phases[1].HealthBarThreshold = 90;
	TestFalse(TEXT("Reject duplicate ratio and bar threshold"), Definition->ValidateDefinition(Error));
	Definition->Phases[1].HealthBarThreshold = -1;
	TestFalse(TEXT("Reject negative threshold"), Definition->ValidateDefinition(Error));
	Definition->Phases[1].HealthBarThreshold = 0;
	Definition->HealthBarCount = 0;
	TestFalse(TEXT("Reject zero scale"), Definition->ValidateDefinition(Error));

	auto* World = UWorld::CreateWorld(EWorldType::Game, false,
		MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()), GetTransientPackage());
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Pawn = World->SpawnActor<ARPGBossTestPawn>();
	if (TestNotNull(TEXT("GAS fixture"), Pawn))
	{
		auto* Boss = Pawn->Boss.Get();
		Boss->Definition->HealthBarCount = 300;
		Boss->Definition->Phases[1].HealthBarThreshold = 150;
		Boss->Definition->Phases[2].bRequiresExplicitTransition = true;
		TestTrue(TEXT("Begin encounter"), Boss->StartEncounter());
		Boss->Definition->HealthBarCount = 200;
		TestEqual(TEXT("Snapshot freezes scale"), Boss->GetBossState().HealthBarCount, 300);
		TestEqual(TEXT("Automatic marker"), Boss->GetBossState().NextPhaseHealthFraction, .5f);
		Pawn->SetTestHealth(51.f);
		TestEqual(TEXT("Above 150 bars"), Boss->GetBossState().PhaseIndex, 0);
		Pawn->SetTestHealth(50.f);
		TestEqual(TEXT("150 bars"), Boss->GetBossState().PhaseIndex, 1);
		TestEqual(TEXT("No HP marker for explicit objective"), Boss->GetBossState().NextPhaseHealthFraction, 0.f);
		TestTrue(TEXT("Reset"), Boss->BeginReset());
		TestEqual(TEXT("Reset clears scale"), Boss->GetBossState().HealthBarCount, 0);
		Pawn->SetTestHealth(100.f);
		TestTrue(TEXT("Restart"), Boss->CompleteReset() && Boss->StartEncounter());
		TestEqual(TEXT("Restart reads new scale"), Boss->GetBossState().HealthBarCount, 200);
		TestEqual(TEXT("New marker"), Boss->GetBossState().NextPhaseHealthFraction, .75f);
	}
	World->EndPlay(EEndPlayReason::Quit);
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
