#include "PlayerClass/RPGPlayerClassLoader.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProperties.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"

namespace
{
	const FName LocalBowArcherId(TEXT("BowArcher"));

	// This optional installation is outside the primary asset scan and must never become a cook dependency.
	// Only trusted, fixed paths are considered. Neither the catalogue nor a save can specify a package.
	FSoftObjectPath FindLocalBowArcher()
	{
#if UE_BUILD_DEVELOPMENT
		if (FPlatformProperties::RequiresCookedData() || IsRunningCookCommandlet()
			|| !(FParse::Param(FCommandLine::Get(), TEXT("RPGEnableLocalBowArcher"))
				|| FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_RPG_LOCAL_BOW_ARCHER")) == TEXT("1")))
			return {};

		const FString Root(TEXT("/Game/LocalRPGAnimations/Bow/"));
		const FString ClassPackage = Root + TEXT("Skills/RetreatShot/DA_Class_BowArcher");
		if (!FPackageName::DoesPackageExist(ClassPackage)
			|| !FPackageName::DoesPackageExist(Root + TEXT("Attack/AM_BowBasicShot"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("Attack/A_BowBasicShot"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("Aim/A_BowFocusEnter"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("Aim/A_BowFocusHold"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("Aim/AM_BowFocusAim"))) return {};
		for (const TCHAR* Skill : { TEXT("RetreatShot"), TEXT("RapidShot"), TEXT("PiercingShot"), TEXT("SnareTrap") })
		{
			const FString Folder = Root + TEXT("Skills/") + Skill + TEXT("/");
			for (const TCHAR* Prefix : { TEXT("DA_Skill_Bow"), TEXT("GA_Bow"), TEXT("DT_Bow"), TEXT("AM_Bow"), TEXT("A_Bow") })
				if (!FPackageName::DoesPackageExist(Folder + Prefix + Skill)) return {};
		}
		return FSoftObjectPath(ClassPackage + TEXT(".DA_Class_BowArcher"));
#else
		return {};
#endif
	}

	const FSoftObjectPath& LocalBowArcherPath()
	{
		// Process opt-in and installed assets are fixed at startup. Never re-probe the filesystem on UI refresh.
		static const FSoftObjectPath Path = FindLocalBowArcher();
		return Path;
	}
}

bool URPGPlayerClassLoader::IsClassAvailableForCreation(FName ClassId)
{
	return !ClassId.IsNone() && (ClassId != LocalBowArcherId || LocalBowArcherPath().IsValid());
}

FRPGSkillAssetLease::~FRPGSkillAssetLease()
{
	if (Handle) Handle->CancelHandle();
}

TSharedPtr<FRPGSkillAssetLease> URPGPlayerClassLoader::AcquireSkillAsset(const FSoftObjectPath& Path, EAssetUse Use)
{
	check(IsInGameThread());
	if (bShuttingDown || !Path.IsValid()) return nullptr;
	if (auto Existing = SkillAssets.FindRef(Path).Pin()) return Existing;

	// Sweep expired paths on misses. Only consumers retain live assets.
	for (auto It = SkillAssets.CreateIterator(); It; ++It)
		if (!It.Value().IsValid()) It.RemoveCurrent();
	const auto Priority = Use == EAssetUse::CastTiming
		? FStreamableManager::AsyncLoadHighPriority : FStreamableManager::DefaultAsyncLoadPriority;
	auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate(), Priority);
	if (!Handle) return nullptr;
	auto Lease = MakeShared<FRPGSkillAssetLease>(MoveTemp(Handle));
	SkillAssets.Add(Path, Lease);
	return Lease;
}

void URPGPlayerClassLoader::Request(const FPrimaryAssetId ClassId, FOnLoaded Callback)
{
	check(IsInGameThread());
	const UObject* Consumer = Callback.GetUObject();
	if (!ensure(Consumer)) return;
	Cancel(Consumer);
	if (bShuttingDown || !ClassId.IsValid() || ClassId.PrimaryAssetType != URPGPlayerClassDefinition::PrimaryAssetType)
	{
		Callback.ExecuteIfBound(nullptr);
		return;
	}
	if (auto* Existing = Pending.Find(ClassId))
	{
		Existing->Consumers.Add(MoveTemp(Callback));
		return;
	}
	const auto Path = ClassId.PrimaryAssetName == LocalBowArcherId
		? LocalBowArcherPath() : UAssetManager::Get().GetPrimaryAssetPath(ClassId);
	if (!Path.IsValid())
	{
		Callback.ExecuteIfBound(nullptr);
		return;
	}

	const uint64 Serial = ++NextSerial;
	auto& Entry = Pending.Add(ClassId);
	Entry.Serial = Serial;
	Entry.Path = Path;
	Entry.Consumers.Add(MoveTemp(Callback));
	auto Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateUObject(this, &ThisClass::Finish, ClassId, Serial));
	// Completion can run inline and even start a new request for the same job.
	if (auto* Current = Pending.Find(ClassId); Current && Current->Serial == Serial)
	{
		Current->Handle = Handle;
		if (!Handle) Finish(ClassId, Serial);
	}
}

void URPGPlayerClassLoader::Finish(const FPrimaryAssetId ClassId, const uint64 Serial)
{
	auto* Entry = Pending.Find(ClassId);
	if (!Entry || Entry->Serial != Serial) return;
	// Keep the stream alive through callbacks, without retaining its assets in the registry.
	FPending Completed = MoveTemp(*Entry);
	Pending.Remove(ClassId);
	auto* Definition = Cast<URPGPlayerClassDefinition>(Completed.Path.ResolveObject());
	if (!IsValid(Definition) || Definition->GetPrimaryAssetId() != ClassId) Definition = nullptr;
	for (auto& Callback : Completed.Consumers)
	{
		if (bShuttingDown) break;
		Callback.ExecuteIfBound(Definition);
	}
}

void URPGPlayerClassLoader::Cancel(const UObject* Consumer)
{
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		auto& Entry = It.Value();
		Entry.Consumers.RemoveAll([Consumer](const FOnLoaded& Callback)
		{
			return !Callback.IsBound() || Callback.IsBoundToObject(Consumer);
		});
		if (Entry.Consumers.IsEmpty())
		{
			auto Handle = MoveTemp(Entry.Handle);
			It.RemoveCurrent();
			if (Handle) Handle->CancelHandle();
		}
	}
}

void URPGPlayerClassLoader::Deinitialize()
{
	bShuttingDown = true;
	SkillAssets.Reset();
	auto Canceled = MoveTemp(Pending);
	for (auto& Entry : Canceled)
		if (Entry.Value.Handle) Entry.Value.Handle->CancelHandle();
	Super::Deinitialize();
}
