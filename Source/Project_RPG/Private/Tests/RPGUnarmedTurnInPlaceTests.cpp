#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGUnarmedTurnInPlaceState.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedTurnInPlacePolicyTest,
    "ProjectRPG.Animation.UnarmedTurnInPlacePolicy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedTurnInPlacePolicyTest::RunTest(const FString&)
{
    using Phase = ERPGUnarmedTurnInPlace;
    FRPGUnarmedTurnInPlaceState State;
    const float Durations[FRPGUnarmedTurnInPlaceState::Count] = {.4f,.4f,.4f,.4f,.4f,.4f,.4f};
    auto Step = [&](float Yaw, float Dt = .05f, bool bEligible = true, FVector Location = FVector::ZeroVector)
    {
        State.Update(Yaw, Location, Dt, bEligible, Durations);
    };
    const float Angles[] = {-45.f,-90.f,-135.f,45.f,90.f,135.f,180.f};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Angles); ++I)
    {
        State.Reset();
        Step(0.f);
        Step(Angles[I]);
        Step(Angles[I]);
        TestTrue(FString::Printf(TEXT("Observed %.0f-degree turn selects corresponding clip"), Angles[I]),
            State.Phase == static_cast<Phase>(I));
        Step(Angles[I], .2f);
        TestTrue(TEXT("Turn progresses"), State.IsActive() && State.Elapsed > 0.f);
        Step(Angles[I], .22f);
        TestFalse(TEXT("Turn completes"), State.IsActive());
        for (int32 J = 0; J < 20; ++J) Step(Angles[I]);
        TestFalse(TEXT("Stable heading never retriggers"), State.IsActive());
    }
    State.Reset();
    Step(170.f);
    Step(-170.f);
    Step(-145.f);
    Step(-145.f);
    TestTrue(TEXT("Yaw wrap uses shortest signed delta"), State.Phase == Phase::Right45);
    Step(-145.f, .05f, false);
    TestFalse(TEXT("Ineligible context clears active state and history"), State.IsActive() || State.bInitialized);
    Step(100.f);
    TestFalse(TEXT("Returning with changed yaw only seeds history"), State.IsActive());

    State.Reset();
    Step(0.f);
    for (int32 I = 0; I < 40; ++I) Step(I % 2 == 0 ? 2.f : -2.f, .016f);
    TestFalse(TEXT("Small oscillating network noise is not a turn"), State.IsActive());
    Step(0.f);
    Step(20.f);
    for (int32 I = 0; I < 5; ++I) Step(20.f);
    Step(40.f);
    for (int32 I = 0; I < 5; ++I) Step(40.f);
    TestFalse(TEXT("Separated small corrections are not accumulated indefinitely"), State.IsActive());

    State.Reset();
    Step(0.f, .02f);
    for (int32 I = 1; I <= 9; ++I) Step(I * -10.f, .02f);
    Step(-90.f, .02f);
    TestTrue(TEXT("Continuous yaw samples select a ninety-degree step"), State.Phase == Phase::Left90);
    Step(90.f, .05f, true, FVector(200, 0, 0));
    TestFalse(TEXT("Translation discontinuity cancels turn and reseeds yaw"), State.IsActive());
    Step(0.f, .5f);
    TestFalse(TEXT("Large time discontinuity resets state"), State.bInitialized || State.IsActive());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedTurnInPlaceRuntimeTest,
    "ProjectRPG.Animation.UnarmedTurnInPlaceRuntime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedTurnInPlaceRuntimeTest::RunTest(const FString&)
{
    // Real movement component, floor, mesh and compiled graph. Changes in
    // actual pawn yaw model existing stationary facing (including target-lock).
    UClass* AnimClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
        TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
    auto* SkeletalMesh = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
    if (!TestNotNull(TEXT("Player AnimBP"), AnimClass) || !TestNotNull(TEXT("Player mesh"), SkeletalMesh)) return false;
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
    auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
        nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Physical turn world"), World)) return false;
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
    if (!TestNotNull(TEXT("RPG player"), Player)) return false;
    auto* ASC = Player->GetRPGAbilitySystemComponent();
    ASC->InitAbilityActorInfo(Player, Player);
    ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
    ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
    auto* Movement = Player->GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    auto* Mesh = Player->GetMesh();
    Mesh->SetSkeletalMesh(SkeletalMesh);
    Mesh->SetAnimInstanceClass(AnimClass);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Movement->SetMovementMode(MOVE_Falling);
    uint64 Frame = GFrameCounter;
    auto Tick = [&](int32 Count = 1)
    {
        for (int32 I = 0; I < Count; ++I)
        {
            Frame = FMath::Max(Frame, GFrameCounter) + 1;
            TGuardValue<uint64> Guard(GFrameCounter, Frame);
            World->Tick(LEVELTICK_All, 1.f / 60.f);
        }
    };
    Tick(120);
    if (!TestTrue(TEXT("Player is at rest on the physical floor"), Movement->IsMovingOnGround())) return false;
    auto* Anim = Cast<URPGPlayerAnimInstance>(Mesh->GetAnimInstance());
    if (!TestNotNull(TEXT("Evaluated ABP instance"), Anim)) return false;
    auto* Active = FindFProperty<FBoolProperty>(AnimClass, TEXT("bUseUnarmedTransitionPose"));
    auto* Sequence = FindFProperty<FObjectPropertyBase>(AnimClass, TEXT("UnarmedTransitionAnimation"));
    auto* Time = FindFProperty<FFloatProperty>(AnimClass, TEXT("UnarmedTransitionTime"));
    if (!Active || !Sequence || !Time) { AddError(TEXT("Shared pose evaluator bindings missing")); return false; }
    auto Clip = [&]() -> const UAnimSequence*
    {
        return Active->GetPropertyValue_InContainer(Anim) ?
            Cast<UAnimSequence>(Sequence->GetObjectPropertyValue_InContainer(Anim)) : nullptr;
    };
    auto IsTurn = [&]() { return Clip() && Clip()->GetName().StartsWith(TEXT("A_CommonIdleTurn")); };
    auto IsClip = [&](FName Name) { return Clip() && Clip()->GetFName() == Name; };
    auto ChangeFacing = [&](float Yaw)
    {
        Player->SetActorRotation(FRotator(0.f, Yaw, 0.f));
        Tick(8);
    };
    bool bHasLocal = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack"));
    for (const TCHAR* Name : { TEXT("A_CommonIdleTurnLeft45"), TEXT("A_CommonIdleTurnLeft90"),
        TEXT("A_CommonIdleTurnLeft135"), TEXT("A_CommonIdleTurnRight45"), TEXT("A_CommonIdleTurnRight90"),
        TEXT("A_CommonIdleTurnRight135"), TEXT("A_CommonIdleTurnAround") })
    {
        bHasLocal &= FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/LocalRPGAnimations/Common/TurnInPlace/%s"), Name));
    }
    TestFalse(TEXT("Idle initialization has no turn"), IsTurn());
    const FVector InitialLocation = Player->GetActorLocation();
    const FGameplayTag TargetLock = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock"));
    ASC->AddLooseGameplayTag(TargetLock);
    ChangeFacing(-90.f);
    TestEqual(TEXT("Stationary unarmed target-facing chooses left 90 only with complete profile"),
        IsClip(TEXT("A_CommonIdleTurnLeft90")), bHasLocal);
    if (bHasLocal)
    {
        TestTrue(TEXT("Selected clip cannot drive movement"), Clip() && !Clip()->HasRootMotion() && Clip()->bForceRootLock);
        const float InitialTime = Time->GetPropertyValue_InContainer(Anim);
        const FVector LeftFoot = Mesh->GetSocketTransform(TEXT("foot_l"), RTS_Component).GetLocation();
        const FVector RightFoot = Mesh->GetSocketTransform(TEXT("foot_r"), RTS_Component).GetLocation();
        double FootMotion = 0.0;
        for (int32 I = 0; I < 18; ++I)
        {
            Tick();
            FootMotion = FMath::Max(FootMotion, FVector::Dist(LeftFoot, Mesh->GetSocketTransform(TEXT("foot_l"), RTS_Component).GetLocation()));
            FootMotion = FMath::Max(FootMotion, FVector::Dist(RightFoot, Mesh->GetSocketTransform(TEXT("foot_r"), RTS_Component).GetLocation()));
        }
        TestTrue(TEXT("Explicit evaluator time progresses"), Time->GetPropertyValue_InContainer(Anim) > InitialTime);
        TestTrue(TEXT("Evaluated graph moves feet in component space during the turn"), FootMotion > 2.0);
    }
    Tick(100);
    TestFalse(TEXT("No repeat once heading has settled"), IsTurn());
    TestTrue(TEXT("Animation never translates capsule"), Player->GetActorLocation().Equals(InitialLocation, 1.f));
    TestTrue(TEXT("Animation never changes authoritative yaw"), FMath::IsNearlyEqual(Player->GetActorRotation().Yaw, -90.0, .1));
    ASC->RemoveLooseGameplayTag(TargetLock);

    ChangeFacing(0.f);
    TestEqual(TEXT("Actual right ninety uses right clip"), IsClip(TEXT("A_CommonIdleTurnRight90")), bHasLocal);
    ASC->AddLooseGameplayTag(RPGCombatControl::StunTag());
    Tick(2);
    TestFalse(TEXT("Stun cancels standing turn"), IsTurn());
    ChangeFacing(135.f);
    TestFalse(TEXT("Blocked facing does not start a pose"), IsTurn());
    ASC->RemoveLooseGameplayTag(RPGCombatControl::StunTag());
    Tick(8);
    TestFalse(TEXT("Recovery reseeds instead of replaying blocked rotation"), IsTurn());

    ChangeFacing(-90.f);
    TestEqual(TEXT("135-degree turn selects correct direction"), IsClip(TEXT("A_CommonIdleTurnRight135")), bHasLocal);
    Movement->Velocity = FVector(300, 0, 0);
    Tick();
    TestFalse(TEXT("Movement preempts standing turn"), IsTurn());
    Movement->StopMovementImmediately();
    Tick(100);
    ChangeFacing(90.f);
    TestEqual(TEXT("180-degree standing turn selects turnaround"), IsClip(TEXT("A_CommonIdleTurnAround")), bHasLocal);
    if (!TestTrue(TEXT("Existing CMC permits jump"), Movement->DoJump(false, 1.f/60.f))) return false;
    Tick(2);
    TestFalse(TEXT("Physical jump preempts standing turn"), IsTurn());
    TestTrue(TEXT("Existing movement still enters falling mode"), Movement->IsFalling());
    Tick(120);
    TestFalse(TEXT("Landing cannot replay the previous heading"), IsTurn());
    Anim->NativeUninitializeAnimation();
    TestFalse(TEXT("Uninitialize clears evaluator state"), Active->GetPropertyValue_InContainer(Anim));
    return true;
}

#endif