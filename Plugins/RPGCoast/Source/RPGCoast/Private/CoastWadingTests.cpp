#if WITH_DEV_AUTOMATION_TESTS

#include "CoastPassage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

namespace
{
    struct FCoastWadingFixture
    {
        UWorld* World = nullptr;
        ACharacter* Character = nullptr;
        ACoastSeaVolume* Sea = nullptr;

        FCoastWadingFixture()
        {
            const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false)
                .CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
            World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
            World->InitializeActorsForPlay(FURL());
            World->BeginPlay();
            World->GetWorldSettings()->NotifyBeginPlay();

            Box(FVector(-200, 0, -30), FVector(100, 200, 50)); // dry: Z=20
            Box(FVector(0, 0, -110), FVector(100, 200, 50)); // shallow: Z=-60
            Box(FVector(200, 0, -190), FVector(100, 200, 50)); // deep: Z=-140
            Box(FVector(375, 0, 50), FVector(75, 200, 50)); // deck: Z=100

            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Sea = World->SpawnActor<ACoastSeaVolume>(FVector(0, 0, -1500), FRotator::ZeroRotator, Params);
            Character = World->SpawnActor<ACharacter>(FVector(-150, 0, 110), FRotator::ZeroRotator, Params);
        }

        void Box(const FVector& Position, const FVector& Extent) const
        {
            auto* Actor = World->SpawnActor<AActor>();
            auto* Component = NewObject<UBoxComponent>(Actor);
            Actor->SetRootComponent(Component);
            Actor->AddInstanceComponent(Component);
            Component->SetRelativeLocation(Position);
            Component->SetBoxExtent(Extent);
            Component->SetMobility(EComponentMobility::Static);
            Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Component->SetCollisionObjectType(ECC_WorldStatic);
            Component->SetCollisionResponseToAllChannels(ECR_Block);
            Component->RegisterComponent();
        }

        UCharacterMovementComponent& Movement() const { return *Character->GetCharacterMovement(); }

        FVector Constrain(const FVector& Start, const FVector& Delta) const
        {
            return ACoastSeaVolume::ConstrainWadingDelta(Movement(), Start, Delta);
        }

        ~FCoastWadingFixture()
        {
            World->EndPlay(EEndPlayReason::Quit);
            World->DestroyWorld(false);
            GEngine->DestroyWorldContext(World);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoastWadingDepthTest, "ProjectRPG.Coast.Wading.DepthBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoastWadingDepthTest::RunTest(const FString&)
{
    FCoastWadingFixture F;
    F.Movement().SetMovementMode(MOVE_Walking);
    TestFalse(TEXT("Coastal volume does not activate swimming"), bool(F.Sea->bWaterVolume));
    TestEqual(TEXT("Walking from land into shallow water remains free"),
        F.Constrain(FVector(-150, 0, 110), FVector(200, 0, -40)), FVector(200, 0, -40));
    const FVector Stop = F.Constrain(FVector(50, 0, 30), FVector(150, 0, 0));
    TestTrue(TEXT("Stops at the depth boundary, not at the shoreline"), Stop.X > 49.0 && Stop.X <= 50.1);
    TestEqual(TEXT("Can retreat to land"), F.Constrain(FVector(50, 0, 30), FVector(-200, 0, 0)),
        FVector(-200, 0, 0));
    TestEqual(TEXT("Can walk parallel to the boundary"), F.Constrain(FVector(95, 0, 30), FVector(0, 80, 0)),
        FVector(0, 80, 0));
    TestTrue(TEXT("A long dash cannot cross deep water onto another dry surface"),
        F.Constrain(FVector(-150, 0, 180), FVector(500, 0, 0)).X < 251.0);

    // A smaller character has a proportionally shallower maximum wading depth.
    F.Character->GetCapsuleComponent()->SetCapsuleSize(25.f, 50.f);
    TestTrue(TEXT("Uses the scaled capsule waist rather than a fixed world height"),
        F.Constrain(FVector(-150, 0, 110), FVector(200, 0, 0)).X <= 50.1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoastWadingFerryTest, "ProjectRPG.Coast.Wading.FerryAndAir",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoastWadingFerryTest::RunTest(const FString&)
{
    FCoastWadingFixture F;
    F.Movement().SetMovementMode(MOVE_Walking);
    TestEqual(TEXT("Ferry deck above the water remains walkable"),
        F.Constrain(FVector(350, 0, 190), FVector(70, 0, 0)), FVector(70, 0, 0));
    const FVector OffDeck = F.Constrain(FVector(350, 0, 190), FVector(-120, 0, 0));
    TestTrue(TEXT("Cannot walk off deck into deep water"), OffDeck.X >= -50.1 && OffDeck.X < -49.0);
    TestEqual(TEXT("An already submerged character can retreat on supported ground"),
        F.Constrain(FVector(150, 0, -50), FVector(-100, 0, 30)), FVector(-100, 0, 30));

    F.Movement().SetMovementMode(MOVE_Falling);
    const FVector Jump = F.Constrain(FVector(50, 0, 220), FVector(340, 0, -80));
    TestTrue(TEXT("Jumping cannot cross the deep part of the sea"), Jump.X > 49.0 && Jump.X <= 50.1);
    TestEqual(TEXT("Falling retains its vertical movement"), Jump.Z, -80.0);
    TestEqual(TEXT("Pure vertical movement is unchanged"),
        F.Constrain(FVector(50, 0, 220), FVector(0, 0, -80)), FVector(0, 0, -80));
    return true;
}

#endif
