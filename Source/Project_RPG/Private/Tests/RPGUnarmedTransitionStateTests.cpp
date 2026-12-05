#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGUnarmedTransitionState.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Character/RPGPlayer.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedTransitionStateTest,
	"ProjectRPG.Animation.UnarmedStartStopTurnPolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedTransitionStateTest::RunTest(const FString&)
{
	using Phase = ERPGUnarmedTransition;
	FRPGUnarmedTransitionState State;
	const float Durations[FRPGUnarmedTransitionState::Count] = {.4f, .4f, .4f, .4f, .4f};
	auto Step = [&](FVector Velocity, float Dt = .05f, bool bEligible = true)
	{
		State.Update(Velocity, Dt, bEligible, Durations);
	};
	const FVector Forward(300.f, 0.f, 0.f), Right(0.f, 300.f, 0.f), Left(0.f, -300.f, 0.f);
	Step(FVector::ZeroVector);
	Step(FVector(10.f, 0.f, 0.f));
	TestTrue(TEXT("Idle speed noise is ignored"), State.Phase == Phase::None);
	Step(Forward);
	TestTrue(TEXT("Idle to locomotion starts once"), State.Phase == Phase::Start && State.Elapsed == 0.f);
	Step(Forward, .2f);
	TestTrue(TEXT("Start progresses without retrigger"), State.Phase == Phase::Start && State.Elapsed > 0.f);
	Step(Forward, .21f);
	TestTrue(TEXT("Start finishes to loop"), State.Phase == Phase::None);
	Step(Right);
	TestTrue(TEXT("90-degree moving turn selects right"), State.Phase == Phase::TurnRight);
	Step(FVector::ZeroVector);
	TestTrue(TEXT("Stopping interrupts a direction change"), State.Phase == Phase::Stop);
	Step(Forward);
	TestTrue(TEXT("Re-start interrupts the stop"), State.Phase == Phase::Start);
	Step(Forward, .2f);
	Step(Forward, .21f);
	Step(Left);
	TestTrue(TEXT("90-degree moving turn selects left"), State.Phase == Phase::TurnLeft);
	Step(Left, .2f);
	Step(Left, .21f);
	Step(Right);
	TestTrue(TEXT("Reversal selects 180-degree turn"), State.Phase == Phase::TurnAround);
	Step(Right, .05f, false);
	TestTrue(TEXT("Combat/riding/air or missing assets reset the cosmetic transition"), State.Phase == Phase::None && !State.bInitialized);
	Step(Forward);
	TestTrue(TEXT("Returning already moving never synthesizes a new start"), State.Phase == Phase::None);
	Step(FVector(20.f, 0.f, 0.f));
	TestTrue(TEXT("Hysteresis retains slow movement"), State.Phase == Phase::None && State.bMoving);
	Step(FVector(5.f, 0.f, 0.f));
	TestTrue(TEXT("Below exit threshold triggers stop"), State.Phase == Phase::Stop);
	Step(FVector::ZeroVector, .5f);
	TestTrue(TEXT("Large discontinuous update resets state"), State.Phase == Phase::None && !State.bInitialized);
	// Gradual changes use a bounded observation window, not a lifetime yaw sum.
	State.Reset();
	Step(Forward);
	for (int32 I = 1; I <= 18; ++I)
	{
		const float Radians = FMath::DegreesToRadians(I * 5.f);
		Step(FVector(300.f * FMath::Cos(Radians), 300.f * FMath::Sin(Radians), 0.f));
		TestTrue(TEXT("Ordinary gradual steering stays in locomotion"), State.Phase == Phase::None);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedTransitionRuntimeTest,
	"ProjectRPG.Animation.UnarmedTransitionRuntimeSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedTransitionRuntimeTest::RunTest(const FString&)
{
	// Exercise the native update of the actual authored AnimBP class. The optional
	// motion pack can be absent on public checkouts; that path must remain neutral.
	UClass* AnimClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	if (!TestNotNull(TEXT("Authored player animation class"), AnimClass)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	auto* Player = World->SpawnActor<ARPGPlayer>();
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	auto* Anim = NewObject<URPGPlayerAnimInstance>(Player->GetMesh(), AnimClass);
	auto* Active = FindFProperty<FBoolProperty>(AnimClass, TEXT("bUseUnarmedTransitionPose"));
	auto* Sequence = FindFProperty<FObjectPropertyBase>(AnimClass, TEXT("UnarmedTransitionAnimation"));
	auto* Time = FindFProperty<FFloatProperty>(AnimClass, TEXT("UnarmedTransitionTime"));
	if (!Active || !Sequence || !Time) { AddError(TEXT("Missing graph presentation bindings")); return false; }
	auto* Movement = Player->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	Anim->NativeInitializeAnimation();
	auto Update = [&](const FVector& Velocity, float Dt)
	{
		Movement->Velocity = Velocity;
		Anim->NativeUpdateAnimation(Dt);
	};
	auto IsActive = [&] { return Active->GetPropertyValue_InContainer(Anim); };
	auto IsClip = [&](const FName Name)
	{
		const UObject* Object = Sequence->GetObjectPropertyValue_InContainer(Anim);
		return Object && Object->GetFName() == Name;
	};
	Update(FVector::ZeroVector, .02f);
	TestFalse(TEXT("Initial idle has no transition"), IsActive());
	Update(FVector(300.f, 0.f, 0.f), .05f);
	const bool bHasLocal = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack"))
		&& FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Common/Transitions/A_CommonStart"));
	if (bHasLocal)
	{
		TestTrue(TEXT("Actual animation instance chooses start"), IsActive() && IsClip(TEXT("A_CommonStart")));
		Update(FVector(300.f, 0.f, 0.f), .2f);
		TestTrue(TEXT("Evaluator time advances"), Time->GetPropertyValue_InContainer(Anim) > 0.f);
		for (int32 I = 0; I < 3; ++I) Update(FVector(300.f, 0.f, 0.f), .2f);
		TestFalse(TEXT("Transition returns to movement loop"), IsActive());
		Update(FVector(0.f, 300.f, 0.f), .05f);
		TestTrue(TEXT("Actual animation instance chooses right turn"), IsActive() && IsClip(TEXT("A_CommonTurnRight")));
		Update(FVector::ZeroVector, .05f);
		TestTrue(TEXT("Actual animation instance chooses stop"), IsActive() && IsClip(TEXT("A_CommonStop")));
		Movement->SetMovementMode(MOVE_Falling);
		Update(FVector(300.f, 0.f, 20.f), .05f);
		TestTrue(TEXT("Airborne animation excludes ground transition"), !IsActive() || IsClip(TEXT("A_CommonJumpStartMoving")) || IsClip(TEXT("A_CommonJumpAir")));
		AddInfo(TEXT("Local transition assets present; evaluated actual selected clips and phase time."));
	}
	else
	{
		TestFalse(TEXT("Absent optional assets preserve ordinary movement"), IsActive());
		AddInfo(TEXT("Optional local pack absent; verified neutral fallback."));
	}
	Anim->NativeUninitializeAnimation();
	TestFalse(TEXT("Uninitialize clears active transition"), IsActive());
	return true;
}

#endif
