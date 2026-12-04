#if WITH_DEV_AUTOMATION_TESTS

#include "Character/RPGPlayer.h"
#include "Component/RPGPlayerMovementComponent.h"
#include "CoastPassage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGCoastMovementIntegrationTest, "ProjectRPG.Coast.Wading.PlayerMovement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGCoastMovementIntegrationTest::RunTest(const FString&)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    const auto MakeFloor = [&](const FVector& Center, const FVector& Extent)
    {
        auto* Actor = World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Actor->AddInstanceComponent(Box);
        Box->SetRelativeLocation(Center);
        Box->SetBoxExtent(Extent);
        Box->SetMobility(EComponentMobility::Static);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Box->SetCollisionObjectType(ECC_WorldStatic);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->RegisterComponent();
    };
    MakeFloor(FVector(-150, 0, -100), FVector(250, 300, 50)); // shallow support: X<=100, Z=-50
    MakeFloor(FVector(300, 0, -250), FVector(200, 300, 50)); // deep support: X>=100, Z=-200
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    World->SpawnActor<ACoastSeaVolume>(FVector(0, 0, -1500), FRotator::ZeroRotator, Params);
    auto* Player = World->SpawnActor<ARPGPlayer>(FVector(0, 0, 150), FRotator::ZeroRotator, Params);
    auto* Movement = Player ? Cast<URPGPlayerMovementComponent>(Player->GetCharacterMovement()) : nullptr;
    if (!TestNotNull(TEXT("Real RPG player movement component"), Movement))
    {
        RPGTestWorld::Destroy(World);
        return false;
    }

    const double GroundedZ = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 48.0;
    Player->SetActorLocation(FVector(0, 0, GroundedZ), false, nullptr, ETeleportType::TeleportPhysics);
    Movement->SetMovementMode(MOVE_Walking);
    FHitResult Hit;
    Movement->SafeMoveUpdatedComponent(FVector(60, 0, 0), FQuat::Identity, true, Hit);
    TestTrue(TEXT("Actual player can move through shallow water"), FMath::IsNearlyEqual(Player->GetActorLocation().X, 60.0, 0.2));
    Movement->SafeMoveUpdatedComponent(FVector(180, 0, 0), FQuat::Identity, true, Hit);
    const double StopX = Player->GetActorLocation().X;
    TestTrue(TEXT("Actual swept movement stops at the waist-depth contour"), StopX > 99.0 && StopX <= 100.1);
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Movement->SafeMoveUpdatedComponent(FVector(20, 0, 0), FQuat::Identity, true, Hit);
    }
    TestTrue(TEXT("Repeated movement cannot accumulate past the boundary"), Player->GetActorLocation().X <= 100.1);
    Movement->SafeMoveUpdatedComponent(FVector(-60, 0, 0), FQuat::Identity, true, Hit);
    TestTrue(TEXT("Retreat is not blocked"), Player->GetActorLocation().X < 41.0);
    TestFalse(TEXT("Actual player stays out of swimming mode"), Movement->IsSwimming());

    Player->SetActorLocation(FVector(60, 0, GroundedZ + 250.0), false, nullptr, ETeleportType::TeleportPhysics);
    Movement->SetMovementMode(MOVE_Falling);
    Movement->SafeMoveUpdatedComponent(FVector(200, 0, -45), FQuat::Identity, true, Hit);
    TestTrue(TEXT("Airborne swept movement also stops"), Player->GetActorLocation().X <= 100.1);
    TestTrue(TEXT("Vertical falling remains intact"), FMath::IsNearlyEqual(Player->GetActorLocation().Z, GroundedZ + 205.0, 0.2));

    RPGTestWorld::Destroy(World);
    return true;
}

#endif
