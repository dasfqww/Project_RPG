#if WITH_DEV_AUTOMATION_TESTS

#include "PlayerClass/RPGPlayerClassLoader.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
class FRPGSharedClassLoadCommand final : public IAutomationLatentCommand
{
public:
	explicit FRPGSharedClassLoadCommand(FAutomationTestBase* InTest) : Test(InTest) {}
	~FRPGSharedClassLoadCommand() override
	{
		if (Instance.IsValid())
		{
			auto* World = Instance->GetWorld();
			Instance->Shutdown();
			if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
		}
	}

	bool Update() override
	{
		if (!Instance.IsValid())
		{
			Instance.Reset(NewObject<UGameInstance>(GEngine));
			Instance->InitializeForMinimalNetRPC(FName(*FString::Printf(TEXT("/Temp/ClassLoader_%s"),
				*FGuid::NewGuid().ToString(EGuidFormats::Digits))));
			auto* Loader = Instance->GetSubsystem<URPGPlayerClassLoader>();
			if (!Test->TestNotNull(TEXT("Per-instance class loader"), Loader)) return true;
			const FPrimaryAssetId Id(TEXT("RPGPlayerClassDefinition:GreatSwordWarrior"));
			Path = UAssetManager::Get().GetPrimaryAssetPath(Id);
			if (!Test->TestTrue(TEXT("Registered player class"), Path.IsValid())) return true;
			Baseline = ActiveHandles();
			Deadline = FPlatformTime::Seconds() + 30;
			using FCallback = URPGPlayerClassLoader::FOnLoaded;
			Loader->Request(FPrimaryAssetId(TEXT("RPGPlayerClassDefinition:MissingFixture")),
				FCallback::CreateWeakLambda(Instance.Get(), [this](auto* Asset)
				{
					bMissingRejected = !Asset;
				}));
			Test->TestTrue(TEXT("Missing job has no default"), bMissingRejected);
			const auto Abandoned = FCallback::CreateWeakLambda(Instance.Get(), [this](auto*) { ++AbandonedCalls; });
			Loader->Request(Id, Abandoned);
			Loader->Cancel(Instance.Get());
			Test->TestEqual(TEXT("Last consumer releases its handle"), ActiveHandles(), Baseline);
			Loader->Request(Id, Abandoned);
			Loader->Request(Id, FCallback::CreateWeakLambda(Loader, [this, Id](URPGPlayerClassDefinition* Asset)
			{
				++CompletedCalls;
				Test->TestTrue(TEXT("Remaining player receives the requested class"), Asset && Asset->GetPrimaryAssetId() == Id);
			}));
			Test->TestEqual(TEXT("Two consumers share one stream"), ActiveHandles(), Baseline + 1);
			Loader->Cancel(Instance.Get());
			Test->TestEqual(TEXT("Departure does not cancel the other player"), ActiveHandles(), Baseline + 1);
			return false;
		}
		if (!CompletedCalls && FPlatformTime::Seconds() < Deadline) return false;
		Test->TestEqual(TEXT("Canceled listeners stay silent"), AbandonedCalls, 0);
		Test->TestEqual(TEXT("Remaining listener completes once"), CompletedCalls, 1);
		Test->TestEqual(TEXT("Completed stream is not pinned"), ActiveHandles(), Baseline);
		return true;
	}
private:
	int32 ActiveHandles() const
	{
		TArray<TSharedRef<FStreamableHandle>> Handles;
		UAssetManager::GetStreamableManager().GetActiveHandles(Path, Handles);
		return Handles.Num();
	}
	FAutomationTestBase* Test;
	TStrongObjectPtr<UGameInstance> Instance;
	FSoftObjectPath Path;
	double Deadline = 0;
	int32 AbandonedCalls = 0, CompletedCalls = 0, Baseline = 0;
	bool bMissingRejected = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSharedClassLoadTest,
	"ProjectRPG.Online.SharedClassLoad", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGSharedClassLoadTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FRPGSharedClassLoadCommand(this));
	return true;
}

#endif
