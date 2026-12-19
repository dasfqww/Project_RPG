#if WITH_DEV_AUTOMATION_TESTS

#include "Ability/RPGGameplayAbility.h"
#include "PlayerClass/RPGPlayerClassLoader.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Engine/AssetManager.h"
#include "Animation/AnimMontage.h"
#include "AnimNotify/RPGAnimNotify_CustomPlaySound.h"
#include "AnimNotify/RPGStreamedNiagara.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Engine/Engine.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "NiagaraSystem.h"
#include "Progression/RPGCharacterProgressionSnapshot.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Manager/Ability/RPGGameplayCueManager.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
class FRPGClassLoadCommand : public IAutomationLatentCommand
{
public:
	explicit FRPGClassLoadCommand(FAutomationTestBase* InTest) : Test(InTest) {}
	~FRPGClassLoadCommand() override
	{
		if (Instance.IsValid())
		{
			auto* World = Instance->GetWorld();
			Instance->Shutdown();
			if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
		}
	}

protected:
	URPGPlayerClassLoader* Start()
	{
		Instance.Reset(NewObject<UGameInstance>(GEngine));
		Instance->InitializeForMinimalNetRPC(FName(*FString::Printf(TEXT("/Temp/ClassLoader_%s"),
			*FGuid::NewGuid().ToString(EGuidFormats::Digits))));
		Deadline = FPlatformTime::Seconds() + 30;
		return Instance->GetSubsystem<URPGPlayerClassLoader>();
	}
	FAutomationTestBase* Test;
	TStrongObjectPtr<UGameInstance> Instance;
	double Deadline = 0;
};

class FRPGLocalClassRestoreCommand final : public FRPGClassLoadCommand
{
public:
	using FRPGClassLoadCommand::FRPGClassLoadCommand;

	bool Update() override
	{
		if (!Instance.IsValid())
		{
			auto* Loader = Start();
			if (!Test->TestNotNull(TEXT("Per-instance class loader"), Loader)) return true;
			const FPrimaryAssetId Id(TEXT("RPGPlayerClassDefinition:BowArcher"));
			Test->TestTrue(TEXT("Normal server options remain available"),
				URPGPlayerClassLoader::IsClassAvailableForCreation(TEXT("GreatSwordWarrior")));
			Test->TestFalse(TEXT("Local class stays outside primary asset scans"),
				UAssetManager::Get().GetPrimaryAssetPath(Id).IsValid());
			const bool bAvailable = URPGPlayerClassLoader::IsClassAvailableForCreation(Id.PrimaryAssetName);
			if (!FParse::Param(FCommandLine::Get(), TEXT("RPGEnableLocalBowArcher"))
				&& FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_RPG_LOCAL_BOW_ARCHER")) != TEXT("1"))
				Test->TestFalse(TEXT("Installed local content requires explicit process opt-in"), bAvailable);

			Loader->Request(Id, URPGPlayerClassLoader::FOnLoaded::CreateWeakLambda(Instance.Get(),
				[this, Id, bAvailable](URPGPlayerClassDefinition* Asset)
				{
					bCompleted = true;
					if (!bAvailable)
					{
						Test->TestNull(TEXT("Restore uses the same local gate as creation"), Asset);
						return;
					}
					if (!Test->TestTrue(TEXT("Resolved the exact class and identity"),
						Asset && Asset->GetPrimaryAssetId() == Id && Asset->IdentityAbility
						&& Asset->IdentityInputTag == FGameplayTag::RequestGameplayTag(TEXT("InputTag.IdentitySkill")))) return;
					CheckRestore(*Asset);
				}));
			if (!bAvailable) Test->TestTrue(TEXT("Unavailable content does not start a stream"), bCompleted);
		}
		if (!bCompleted && FPlatformTime::Seconds() < Deadline) return false;
		Test->TestTrue(TEXT("Class request completed"), bCompleted);
		return true;
	}

private:
	void CheckRestore(URPGPlayerClassDefinition& Asset) const
	{
		const auto* Growth = NewObject<URPGPlayerSkillComponent>();
		FRPGCharacterProgressionSnapshot Record;
		Record.ClassId = Asset.GetPrimaryAssetId();
		Record.SkillSlots.SetNum(URPGPlayerClassDefinition::MaxCombatSkills);
		FRPGPlayerSkillRestoreData Restored;
		FText Error;
		for (const TCHAR* Name : { TEXT("RetreatShot"), TEXT("RapidShot"), TEXT("PiercingShot"), TEXT("SnareTrap") })
		{
			const auto Tag = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("Player.Ability.Skill.Bow.")) + Name)));
			Record.SkillSlots[Record.Skills.Num()] = Tag;
			Record.Skills.Add(FRPGSavedProgressionSkill{Tag, 1, {TEXT(""), TEXT("")}});
			if (Record.Skills.Num() < 2) continue;
			if (Record.Skills.Num() == 3)
			{
				Record.bIdentityUnlocked = true;
				Record.Skills[0].Level = 4;
				Record.TotalSP = Record.UsedSP = 3;
				Record.SkillSlots.Swap(0, 7);
			}
			const bool bRestored = Record.BuildSkillRestoreData(Asset, *Growth, Restored, Error);
			if (!Test->TestTrue(FString(TEXT("Saved progression restores. ")) + Error.ToString(), bRestored)) return;
			if (!Test->TestEqual(TEXT("Only earned skills restore"), Restored.AcquiredSkills.Num(), Record.Skills.Num())) return;
			Test->TestEqual(TEXT("Identity unlock follows progression"), Restored.bIdentityUnlocked, Record.bIdentityUnlocked);
			Test->TestEqual(TEXT("SP investment survives restore"), Restored.AcquiredSkills[0].SaveData.SkillLevel, Record.Skills[0].Level);
		}
		Record.SkillSlots[0] = Record.SkillSlots[7];
		Test->TestFalse(TEXT("Duplicate slots are still rejected"), Record.BuildSkillRestoreData(Asset, *Growth, Restored, Error));
	}
	bool bCompleted = false;
};

class FRPGSharedClassLoadCommand final : public FRPGClassLoadCommand
{
public:
	using FRPGClassLoadCommand::FRPGClassLoadCommand;

	bool Update() override
	{
		if (!Instance.IsValid())
		{
			auto* Loader = Start();
			if (!Test->TestNotNull(TEXT("Per-instance class loader"), Loader)) return true;
			const FPrimaryAssetId Id(TEXT("RPGPlayerClassDefinition:GreatSwordWarrior"));
			Path = UAssetManager::Get().GetPrimaryAssetPath(Id);
			if (!Test->TestTrue(TEXT("Registered player class"), Path.IsValid())) return true;
			Measure(TEXT("BeforeClass"));
			Baseline = ActiveHandles();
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
	FSoftObjectPath Path;
	int32 AbandonedCalls = 0, CompletedCalls = 0, Baseline = 0;
	bool bMissingRejected = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGLocalClassRestoreTest,
	"ProjectRPG.Online.LocalClassRestore", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGLocalClassRestoreTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FRPGLocalClassRestoreCommand(this));
	return true;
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
