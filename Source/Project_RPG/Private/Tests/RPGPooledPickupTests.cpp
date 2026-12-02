#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/Fragment/RPGItemFragment.h"
#include "Item/Manifest/RPGItemManifest.h"
#include "Item/PickUp/RPGPickUpBase.h"
#include "Manager/ObjectManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPooledPickupActivationTest, "ProjectRPG.Item.PooledPickup.ActivationOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPooledPickupActivationTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false,
        MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
    if (!TestNotNull(TEXT("Game world"), World)) { return false; }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    FItemManifest Manifest;
    UClass* PickupClass = ARPGPickUpBase::StaticClass();
    const FName PoolName(TEXT("PooledPickupActivation"));
    const FClassProperty* ClassProperty = FindFProperty<FClassProperty>(
        FItemManifest::StaticStruct(), TEXT("PickupActorClass"));
    const FNameProperty* NameProperty = FindFProperty<FNameProperty>(
        FItemManifest::StaticStruct(), TEXT("TagName"));
    if (!TestNotNull(TEXT("Pickup class property"), ClassProperty)
        || !TestNotNull(TEXT("Pool name property"), NameProperty))
    {
        return false;
    }
    ClassProperty->SetObjectPropertyValue_InContainer(&Manifest, PickupClass);
    NameProperty->SetPropertyValue_InContainer(&Manifest, PoolName);
    const FVector FirstLocation(100, 200, 300);
    const FVector NextLocation(400, 500, 600);

    ARPGPickUpBase* Pickup = nullptr;
    int32 SpawnCount = 0;
    const FDelegateHandle SpawnedHandle = World->AddOnActorSpawnedHandler(
        FOnActorSpawned::FDelegate::CreateLambda([&](AActor* Actor)
        {
            if (ARPGPickUpBase* Spawned = Cast<ARPGPickUpBase>(Actor))
            {
                ++SpawnCount;
                Pickup = Spawned;
                TestTrue(TEXT("Fresh pickup is hidden before manifest initialization"), Pickup->IsHidden());
                TestFalse(TEXT("Fresh pickup collision is disabled before initialization"), Pickup->GetActorEnableCollision());
                if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Pickup->GetRootComponent()))
                {
                    TestFalse(TEXT("Fresh pooled mesh simulation is disabled before initialization"), Mesh->BodyInstance.bSimulatePhysics);
                }
                TestEqual(TEXT("Fresh pickup spawns at the requested location"), Pickup->GetActorLocation(), FirstLocation);
            }
        }));
    ON_SCOPE_EXIT { World->RemoveOnActorSpawnedHandler(SpawnedHandle); };

    if (!TestTrue(TEXT("Manifest spawns a pickup"), Manifest.SpawnPickupActor(World, FirstLocation, FRotator::ZeroRotator))
        || !TestNotNull(TEXT("Spawned pickup"), Pickup))
    {
        return false;
    }
    const FGuid FirstDropId = Pickup->GetPickupDropId();
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Pickup->GetRootComponent());
    if (!TestNotNull(TEXT("Pickup mesh"), Mesh)) { return false; }
    TestTrue(TEXT("Fresh pickup is active after initialization"),
        FirstDropId.IsValid() && !Pickup->IsHidden() && Pickup->GetActorEnableCollision());
    TestTrue(TEXT("Fresh pickup restores authored simulation"), Mesh->BodyInstance.bSimulatePhysics);
    Pickup->PickedUp();
    TestFalse(TEXT("Returned pickup suspends simulation"), Mesh->BodyInstance.bSimulatePhysics);

    UObjectManager* Objects = UObjectManager::Get(World);
    AActor* Relocated = Objects->SpawnPooledObjectInactive(
        PoolName, PickupClass, FTransform(NextLocation));
    if (!TestEqual(TEXT("The manager lends the same pickup"), Relocated, static_cast<AActor*>(Pickup)))
    {
        return false;
    }
    TestEqual(TEXT("Pooled pickup is relocated before activation"), Pickup->GetActorLocation(), NextLocation);
    TestTrue(TEXT("Relocated pickup stays hidden"), Pickup->IsHidden());
    TestFalse(TEXT("Relocated pickup collision stays disabled"), Pickup->GetActorEnableCollision());
    TestFalse(TEXT("Relocated pickup simulation stays disabled"), Mesh->BodyInstance.bSimulatePhysics);
    Objects->Despawn(PoolName, Pickup);

    TestTrue(TEXT("Manifest reuses the pickup"), Manifest.SpawnPickupActor(World, NextLocation, FRotator::ZeroRotator));
    TestEqual(TEXT("The pool allocates only one pickup"), SpawnCount, 1);
    TestEqual(TEXT("The reactivated pickup is at the new location"), Pickup->GetActorLocation(), NextLocation);
    TestTrue(TEXT("Reused pickup has a new drop identity"), Pickup->GetPickupDropId().IsValid()
        && Pickup->GetPickupDropId() != FirstDropId);
    TestTrue(TEXT("Reused pickup becomes available and collidable"),
        Pickup->IsAvailableForPickup() && Pickup->GetActorEnableCollision());
    TestTrue(TEXT("Reused pickup restores authored simulation"), Mesh->BodyInstance.bSimulatePhysics);
    return true;
}

#endif
