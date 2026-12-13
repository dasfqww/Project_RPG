#pragma once

#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Tests/RPGTestWorldCleanup.h"

// A real game instance owns the shared loader. These tests advance the world
// directly, so finish only the requests already issued by the game.
struct FRPGBowStreamTest
{
	TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};
	const uint64 PreviousFrame = GFrameCounter;

	UWorld* CreateWorld()
	{
		Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
		return Instance->GetWorld();
	}

	~FRPGBowStreamTest()
	{
		if (auto* World = Instance->GetWorld())
		{
			Instance->Shutdown();
			RPGTestWorld::Destroy(World);
		}
		GFrameCounter = PreviousFrame;
	}

	static bool HasRequest(const FSoftObjectPath& Path)
	{
		TArray<TSharedRef<FStreamableHandle>> Handles;
		UAssetManager::GetStreamableManager().GetActiveHandles(Path, Handles);
		return !Handles.IsEmpty();
	}

	static bool WaitForPose(FAutomationTestBase& Test, const FSoftObjectPath& Path)
	{
		TArray<TSharedRef<FStreamableHandle>> Handles;
		UAssetManager::GetStreamableManager().GetActiveHandles(Path, Handles);
		if (!FPackageName::DoesPackageExist(Path.GetLongPackageName()))
			return Test.TestTrue(TEXT("Missing pack does not start a load"), Handles.IsEmpty());
		if (!Test.TestFalse(Path.ToString() + TEXT(" requested before input"), Handles.IsEmpty())) return false;
		for (const auto& Handle : Handles) Handle->WaitUntilComplete();
		return Test.TestNotNull(Path.ToString(), IRPGWeaponMontageSource::FindReadyMontage(Path));
	}
};
