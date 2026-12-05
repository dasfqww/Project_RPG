#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGUnarmedJumpState.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedJumpStateTest,
	"ProjectRPG.Animation.UnarmedJumpPolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedJumpStateTest::RunTest(const FString&)
{
	using Phase = ERPGUnarmedJumpPhase;
	FRPGUnarmedJumpState State;
	const float Durations[FRPGUnarmedJumpState::Count] = {.20f, .20f, .50f, .40f, .35f, .30f};
	auto Step = [&](FVector Velocity, bool bFalling, float Dt = .05f, bool bEligible = true)
	{
		State.Update(Velocity, Dt, bEligible, !bFalling, bFalling, Durations);
	};
	Step(FVector::ZeroVector, false);
	TestFalse(TEXT("Initial grounded state has no jump pose"), State.IsActive());
	Step(FVector(0, 0, 400), true);
	TestTrue(TEXT("Standing jump chooses idle takeoff"), State.Phase == Phase::TakeoffIdle && State.Elapsed == 0.f);
	Step(FVector(0, 0, 250), true, .10f);
	TestTrue(TEXT("Takeoff progresses without repeating"), State.Phase == Phase::TakeoffIdle && State.Elapsed > 0.f);
	Step(FVector(0, 0, -20), true);
	TestTrue(TEXT("Falling at apex immediately enters air loop"), State.Phase == Phase::AirLoop);
	for (int32 I = 0; I < 20; ++I) Step(FVector(0, 0, -500), true, .12f);
	TestTrue(TEXT("Long fall loops in bounded time"), State.Phase == Phase::AirLoop && State.Elapsed < .50f);
	Step(FVector::ZeroVector, false);
	TestTrue(TEXT("Actual ground contact selects idle landing"), State.Phase == Phase::LandIdle);
	Step(FVector::ZeroVector, false, .21f);
	TestTrue(TEXT("Landing persists while grounded"), State.Phase == Phase::LandIdle);
	Step(FVector::ZeroVector, false, .21f);
	TestFalse(TEXT("Landing finishes exactly once"), State.IsActive());
	Step(FVector(300, 0, 400), true);
	TestTrue(TEXT("Running jump uses moving takeoff"), State.Phase == Phase::TakeoffMoving);
	Step(FVector(300, 0, 100), true, .21f);
	TestTrue(TEXT("Takeoff finishes while still rising"), State.Phase == Phase::AirLoop);
	Step(FVector(300, 0, 0), false);
	TestTrue(TEXT("Running landing follows actual horizontal speed"), State.Phase == Phase::LandRun);
	Step(FVector(100, 0, 400), true);
	TestTrue(TEXT("A new jump interrupts landing"), State.Phase == Phase::TakeoffMoving);
	Step(FVector(100, 0, 0), false);
	TestTrue(TEXT("Short genuine jump still lands at walking speed"), State.Phase == Phase::LandWalk);
	Step(FVector(100, 0, -10), true);
	TestTrue(TEXT("Ledge drop skips takeoff"), State.Phase == Phase::AirLoop);
	Step(FVector(100, 0, 0), false);
	TestFalse(TEXT("Brief floor correction does not invent a landing"), State.IsActive());
	Step(FVector(100, 0, -150), true);
	Step(FVector(100, 0, -200), true, .15f);
	Step(FVector(100, 0, 0), false);
	TestTrue(TEXT("Ledge fall with actual air time lands"), State.Phase == Phase::LandWalk);
	Step(FVector(100, 0, 400), true, .05f, false);
	TestTrue(TEXT("Ineligible combat/mount/etc clears the pose and history"), !State.IsActive() && !State.bInitialized);
	Step(FVector(100, 0, 400), true);
	TestTrue(TEXT("Late observation in midair does not synthesize takeoff"), State.Phase == Phase::AirLoop);
	Step(FVector(100, 0, 0), false);
	TestFalse(TEXT("Unobserved landing is not synthesized"), State.IsActive());
	State.Update(FVector::ZeroVector, .05f, true, false, false, Durations);
	TestTrue(TEXT("Swimming or custom movement resets history"), !State.bInitialized && !State.IsActive());
	Step(FVector::ZeroVector, false);
	Step(FVector(0, 0, 400), true);
	Step(FVector(0, 0, 100), true, .5f);
	TestTrue(TEXT("Discontinuous update resets cosmetic state"), !State.IsActive() && !State.bInitialized);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedJumpRuntimeTest,
	"ProjectRPG.Animation.UnarmedJumpRuntimeSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedJumpRuntimeTest::RunTest(const FString&)
{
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
	if (!Active || !Sequence || !Time) { AddError(TEXT("Missing shared evaluator bindings")); return false; }
	auto* Movement = Player->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	Anim->NativeInitializeAnimation();
	auto Step = [&](EMovementMode Mode, FVector Velocity, float Dt = .05f)
	{
		Movement->SetMovementMode(Mode);
		Movement->Velocity = Velocity;
		Anim->NativeUpdateAnimation(Dt);
	};
	auto IsActive = [&] { return Active->GetPropertyValue_InContainer(Anim); };
	auto IsClip = [&](FName Name)
	{
		const UAnimSequence* Clip = Cast<UAnimSequence>(Sequence->GetObjectPropertyValue_InContainer(Anim));
		return IsActive() && Clip && Clip->GetFName() == Name && !Clip->HasRootMotion() && Clip->bForceRootLock;
	};
	bool bHasLocal = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack"));
	for (const TCHAR* Name : {TEXT("A_CommonJumpStart"), TEXT("A_CommonJumpStartMoving"), TEXT("A_CommonJumpAir"),
		TEXT("A_CommonLandIdle"), TEXT("A_CommonLandWalk"), TEXT("A_CommonLandRun")})
	{
		bHasLocal &= FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/Jump/%s"), Name));
	}
	Step(MOVE_Walking, FVector::ZeroVector);
	TestFalse(TEXT("Grounded initialization has no transient pose"), IsActive());
	Step(MOVE_Falling, FVector(0, 0, 400));
	if (bHasLocal)
	{
		TestTrue(TEXT("Real AnimBP selects standing jump"), IsClip(TEXT("A_CommonJumpStart")));
		Step(MOVE_Falling, FVector(0, 0, 300), .12f);
		TestTrue(TEXT("Takeoff evaluator time progresses"), Time->GetPropertyValue_InContainer(Anim) > 0.f);
		Step(MOVE_Falling, FVector(0, 0, -150));
		TestTrue(TEXT("Falling switches to air loop"), IsClip(TEXT("A_CommonJumpAir")));
		Step(MOVE_Falling, FVector(0, 0, -300), .2f);
		TestTrue(TEXT("Air loop advances"), Time->GetPropertyValue_InContainer(Anim) > 0.f);
		Step(MOVE_Walking, FVector::ZeroVector);
		TestTrue(TEXT("Actual ground movement mode selects standing land"), IsClip(TEXT("A_CommonLandIdle")));
		for (int32 I = 0; I < 4; ++I) Step(MOVE_Walking, FVector::ZeroVector, .2f);
		TestFalse(TEXT("Landing returns to grounded graph"), IsActive());
		Step(MOVE_Walking, FVector(300, 0, 0));
		Step(MOVE_Falling, FVector(300, 0, 400));
		TestTrue(TEXT("Air entry supersedes any ground start"), IsClip(TEXT("A_CommonJumpStartMoving")));
		Step(MOVE_Falling, FVector(300, 0, -200), .15f);
		Step(MOVE_Walking, FVector(300, 0, 0));
		TestTrue(TEXT("Moving impact selects running recovery"), IsClip(TEXT("A_CommonLandRun")));
		for (int32 I = 0; I < 4; ++I) Step(MOVE_Walking, FVector(300, 0, 0), .2f);
		TestFalse(TEXT("No false ground start after moving landing"), IsActive());
		Step(MOVE_Falling, FVector(100, 0, -150), .15f);
		TestTrue(TEXT("Ledge drop avoids jump launch"), IsClip(TEXT("A_CommonJumpAir")));
		Step(MOVE_Walking, FVector(100, 0, 0));
		TestTrue(TEXT("Lower speed impact selects walk recovery"), IsClip(TEXT("A_CommonLandWalk")));
		Step(MOVE_Swimming, FVector(100, 0, 0));
		TestFalse(TEXT("Non-jump movement cancels recovery"), IsActive());
		AddInfo(TEXT("All six local unarmed jump clips selected on the authored ABP class; evaluator timing and landing priority verified."));
	}
	else
	{
		TestFalse(TEXT("Incomplete or absent jump profile preserves ordinary airborne pose"), IsActive());
		Step(MOVE_Falling, FVector(0, 0, -150));
		Step(MOVE_Walking, FVector::ZeroVector);
		TestFalse(TEXT("No optional landing is invented"), IsActive());
		AddInfo(TEXT("Optional jump profile unavailable; original evaluator stays neutral."));
	}
	Anim->NativeUninitializeAnimation();
	TestFalse(TEXT("Uninitialize clears the shared jump pose"), IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedPhysicalJumpTest,
	"ProjectRPG.Animation.UnarmedPhysicalJump",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedPhysicalJumpTest::RunTest(const FString&)
{
	// Use the real movement component, player mesh and compiled AnimBP. Unlike
	// the phase table test, gravity and actual floor collision own all mode changes.
	UClass* AnimClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	auto* SkeletalMesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	if (!TestNotNull(TEXT("Player AnimBP"), AnimClass) || !TestNotNull(TEXT("Player skeletal mesh"), SkeletalMesh)) return false;
	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Physical jump world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Floor = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Floor->AddInstanceComponent(Box);
	Box->SetBoxExtent(FVector(2000, 2000, 50));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -50));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ARPGPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Real RPG player"), Player)) return false;
	auto* ASC = Player->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	auto* Movement = Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Player->GetMesh()->SetSkeletalMesh(SkeletalMesh);
	Player->GetMesh()->SetAnimInstanceClass(AnimClass);
	Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Movement->SetMovementMode(MOVE_Falling);
	uint64 Frame = GFrameCounter;
	auto Tick = [&]
	{
		Frame = FMath::Max(Frame, GFrameCounter) + 1;
		TGuardValue<uint64> Guard(GFrameCounter, Frame);
		World->Tick(LEVELTICK_All, 1.f / 60.f);
	};
	for (int32 I = 0; I < 120; ++I) Tick();
	if (!TestTrue(TEXT("Player rests on the collision floor"), Movement->IsMovingOnGround())) return false;
	auto* Anim = Cast<URPGPlayerAnimInstance>(Player->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("Actual evaluated player animation instance"), Anim)) return false;
	auto* Active = FindFProperty<FBoolProperty>(AnimClass, TEXT("bUseUnarmedTransitionPose"));
	auto* ClipProperty = FindFProperty<FObjectPropertyBase>(AnimClass, TEXT("UnarmedTransitionAnimation"));
	if (!Active || !ClipProperty) { AddError(TEXT("Missing evaluator binding")); return false; }
	bool bHasLocal = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack"));
	for (const TCHAR* Name : {TEXT("A_CommonJumpStart"), TEXT("A_CommonJumpStartMoving"), TEXT("A_CommonJumpAir"),
		TEXT("A_CommonLandIdle"), TEXT("A_CommonLandWalk"), TEXT("A_CommonLandRun")})
	{
		bHasLocal &= FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/Jump/%s"), Name));
	}
	const double StartZ = Player->GetActorLocation().Z;
	double MaxZ = StartZ;
	bool bSawFall = false, bSawLand = false, bSawTakeoffClip = false, bSawAirClip = false, bSawLandClip = false;
	if (!TestTrue(TEXT("Existing CMC accepts an actual jump"), Movement->DoJump(false, 1.f / 60.f))) return false;
	for (int32 I = 0; I < 180; ++I)
	{
		Tick();
		MaxZ = FMath::Max(MaxZ, Player->GetActorLocation().Z);
		bSawFall |= Movement->IsFalling();
		bSawLand |= bSawFall && Movement->IsMovingOnGround();
		if (Active->GetPropertyValue_InContainer(Anim))
		{
			const UObject* Clip = ClipProperty->GetObjectPropertyValue_InContainer(Anim);
			const FName Name = Clip ? Clip->GetFName() : NAME_None;
			bSawTakeoffClip |= Name == TEXT("A_CommonJumpStart") && Movement->IsFalling();
			bSawAirClip |= Name == TEXT("A_CommonJumpAir") && Movement->IsFalling();
			bSawLandClip |= Name == TEXT("A_CommonLandIdle") && Movement->IsMovingOnGround();
		}
	}
	TestTrue(TEXT("Physical jump rises and actually lands"), bSawFall && bSawLand && MaxZ > StartZ + 20.0);
	TestTrue(TEXT("Player returns to the same floor"), FMath::IsNearlyEqual(Player->GetActorLocation().Z, StartZ, 3.0));
	TestEqual(TEXT("Physical takeoff pose eligibility"), bSawTakeoffClip, bHasLocal);
	TestEqual(TEXT("Physical air pose eligibility"), bSawAirClip, bHasLocal);
	TestEqual(TEXT("Physical landing pose eligibility"), bSawLandClip, bHasLocal);
	TestFalse(TEXT("Landing returns to ordinary locomotion"), Active->GetPropertyValue_InContainer(Anim));
	return true;
}

#endif
