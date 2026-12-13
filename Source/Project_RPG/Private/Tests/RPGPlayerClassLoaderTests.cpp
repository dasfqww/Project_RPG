#if WITH_DEV_AUTOMATION_TESTS

#include "PlayerClass/RPGPlayerClassLoader.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Engine/AssetManager.h"
#include "Animation/AnimMontage.h"
#include "AnimNotify/RPGAnimNotify_CustomPlaySound.h"
#include "AnimNotify/RPGStreamedNiagara.h"
#include "Engine/Engine.h"
#include "HAL/PlatformMemory.h"
#include "NiagaraSystem.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Manager/Ability/RPGGameplayCueManager.h"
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
			Measure(TEXT("BeforeClass"));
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
				Test->TestTrue(TEXT("Identity timing is ready with the job before combat"),
					Asset && Asset->IdentityEntryMontage && Asset->IdentityEntryMontage->GetFName() == TEXT("AM_ActivateRage"));
				const auto* Binding = Asset ? Asset->FindSkill(FGameplayTag::RequestGameplayTag(
					TEXT("Player.Ability.Skill.Charge"))) : nullptr;
				if (Binding && Binding->Definition)
				{
					Effect = Binding->Definition->SkillVFX.ToSoftObjectPath();
					const auto* Montage = Binding->Definition->SkillMontage.Get();
					TSet<FSoftObjectPath> Presentation;
					GatherRPGMontagePresentation(Montage, Presentation);
					Test->TestTrue(TEXT("Charge trail is streamed separately from its timing"), Montage &&
						Montage->Notifies.ContainsByPredicate([&Presentation](const FAnimNotifyEvent& Event)
						{
							const auto* Trail = Cast<URPGStreamedNiagaraTrail>(Event.NotifyStateClass);
							return Trail && !Trail->Template && !Event.bTriggerOnDedicatedServer && Event.GetDuration() > 0.f
								&& Presentation.Contains(Trail->StreamedSystem.ToSoftObjectPath());
						}));
					Test->TestTrue(TEXT("Charge timing retains its streamed sound notify"), Montage &&
						Montage->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event)
						{
							const auto* Audio = Cast<URPGAnimNotify_CustomPlaySound>(Event.Notify);
							return Audio && !Audio->Sound && !Audio->StreamedSound.IsNull();
						}));
				}
				Test->TestTrue(TEXT("Remaining player receives the requested class"), Asset && Asset->GetPrimaryAssetId() == Id);
			}));
			Test->TestEqual(TEXT("Two consumers share one stream"), ActiveHandles(), Baseline + 1);
			Loader->Cancel(Instance.Get());
			Test->TestEqual(TEXT("Departure does not cancel the other player"), ActiveHandles(), Baseline + 1);
			return false;
		}
		if (!CompletedCalls && FPlatformTime::Seconds() < Deadline) return false;
		if (Lease)
		{
			if (!Effect.ResolveObject() && FPlatformTime::Seconds() < Deadline) return false;
			Test->TestNotNull(TEXT("Stream resolves an authored Niagara system"), Cast<UNiagaraSystem>(Effect.ResolveObject()));
			Measure(TEXT("OwnerEffect"));
			Lease.Reset();
			Test->TestEqual(TEXT("Last completed lease releases the effect"), ActiveHandles(), Baseline);
			return true;
		}
		Test->TestEqual(TEXT("Canceled listeners stay silent"), AbandonedCalls, 0);
		Test->TestEqual(TEXT("Remaining listener completes once"), CompletedCalls, 1);
		Test->TestEqual(TEXT("Completed stream is not pinned"), ActiveHandles(), Baseline);
		if (!Test->TestTrue(TEXT("Charge effect reference survives migration"), Effect.IsValid())) return true;
		Measure(TEXT("ClassOnly"));
		Path = Effect;
		Baseline = ActiveHandles();
		auto* Loader = Instance->GetSubsystem<URPGPlayerClassLoader>();
		Lease = Loader->AcquireSkillAsset(Path);
		Lease.Reset();
		Test->TestEqual(TEXT("Abandoned stream released"), ActiveHandles(), Baseline);
		Lease = Loader->AcquireSkillAsset(Path);
		auto Other = Loader->AcquireSkillAsset(Path);
		Test->TestTrue(TEXT("Consumers share the same effect lease"), Lease && Lease == Other);
		Other.Reset();
		Test->TestEqual(TEXT("Remaining consumer holds a single stream"), ActiveHandles(), Baseline + 1);
		return !Lease;
	}
private:
	void Measure(const TCHAR* Stage) const
	{
		int32 GamePackages = 0;
		for (TObjectIterator<UPackage> It; It; ++It)
			if (It->GetName().StartsWith(TEXT("/Game/"))) ++GamePackages;
		const auto Memory = FPlatformMemory::GetStats();
		UE_LOG(LogTemp, Display, TEXT("JOB_STREAM %s GamePackages=%d UsedPhysical=%llu PeakPhysical=%llu Effect=%d"),
			Stage, GamePackages, static_cast<uint64>(Memory.UsedPhysical), static_cast<uint64>(Memory.PeakUsedPhysical),
			Effect.IsValid() ? int32(Effect.ResolveObject() != nullptr) : INDEX_NONE);
	}
	FSoftObjectPath Effect;
	TSharedPtr<FRPGSkillAssetLease> Lease;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGMontagePresentationTest,
	"ProjectRPG.Online.MontagePresentation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGMontagePresentationTest::RunTest(const FString&)
{
	// An observer starts with the replicated montage alone. No class or ability lookup.
	for (const TCHAR* Name : { TEXT("PlayerSkill"), TEXT("AssultBlade_Combo"), TEXT("AssultBlade_Charge"),
		TEXT("PlayerChargeSkill"), TEXT("PlayerToggleSkill"), TEXT("GreatSword_DefaultAttack"),
		TEXT("GreatSword_DefaultAttack_Rage"), TEXT("ActivateRage"), TEXT("GreatSword_Equip"),
		TEXT("Player_Death"), TEXT("Player_HitReaction"), TEXT("Roll") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Blueprints/Character/Player/Anim/Montage/AM_%s.AM_%s"), Name, Name);
		const auto* Montage = LoadObject<UAnimMontage>(nullptr, *Path);
		if (!TestNotNull(Path, Montage)) continue;
		TSet<FSoftObjectPath> Paths;
		GatherRPGMontagePresentation(Montage, Paths);
		TestFalse(Path + TEXT(" has presentation"), Paths.IsEmpty());
		for (const auto& Event : Montage->Notifies)
		{
			if (const auto* Sound = Cast<URPGAnimNotify_CustomPlaySound>(Event.Notify))
				TestTrue(Path + TEXT(" soft sound"), !Sound->Sound && Paths.Contains(Sound->StreamedSound.ToSoftObjectPath()));
			if (Cast<UAnimNotify_PlayNiagaraEffect>(Event.Notify))
			{
				const auto* Impact = Cast<URPGStreamedNiagaraImpact>(Event.Notify);
				TestTrue(Path + TEXT(" soft impact"), Impact && !Impact->Template && !Event.bTriggerOnDedicatedServer
					&& Paths.Contains(Impact->StreamedSystem.ToSoftObjectPath()));
			}
			if (Cast<UAnimNotifyState_TimedNiagaraEffect>(Event.NotifyStateClass))
			{
				const auto* Trail = Cast<URPGStreamedNiagaraTrail>(Event.NotifyStateClass);
				TestTrue(Path + TEXT(" soft trail"), Trail && !Trail->Template && !Event.bTriggerOnDedicatedServer
					&& Paths.Contains(Trail->StreamedSystem.ToSoftObjectPath()));
			}
		}
		for (const auto& Asset : Paths)
			TestNotNull(Asset.ToString(), Asset.TryLoad());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGCueLoadingPolicyTest,
	"ProjectRPG.Online.CueLoadingPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGCueLoadingPolicyTest::RunTest(const FString&)
{
	const auto* Manager = URPGGameplayCueManager::Get();
	if (!TestNotNull(TEXT("GAS uses the configured project manager"), Manager)) return false;
	TestFalse(TEXT("Cue registry avoids startup loads"), Manager->ShouldSyncLoadRuntimeObjectLibraries()
		|| Manager->ShouldAsyncLoadRuntimeObjectLibraries());
	TestTrue(TEXT("Missing cues use asynchronous dispatch only"), Manager->ShouldAsyncLoadMissingGameplayCues()
		&& !Manager->ShouldSyncLoadMissingGameplayCues());
	return true;
}

#endif
