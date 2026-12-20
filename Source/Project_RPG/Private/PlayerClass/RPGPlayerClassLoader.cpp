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
	// This optional installation is outside the primary asset scan and must never become a cook dependency.
	// Only trusted, fixed paths are considered. Neither the catalogue nor a save can specify a package.
	bool LocalContentEnabled(const TCHAR* Switch, const TCHAR* Environment)
	{
#if UE_BUILD_DEVELOPMENT
		return !FPlatformProperties::RequiresCookedData() && !IsRunningCookCommandlet()
			&& (FParse::Param(FCommandLine::Get(), Switch) || FPlatformMisc::GetEnvironmentVariable(Environment) == TEXT("1"));
#else
		return false;
#endif
	}

	FSoftObjectPath FindLocalBowArcher()
	{
		if (!LocalContentEnabled(TEXT("RPGEnableLocalBowArcher"), TEXT("PROJECT_RPG_LOCAL_BOW_ARCHER"))) return {};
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
	}

	// The local animation set may serve several jobs. Loading a staff must not
	// require the other staff user's skill assets or opt-in flag.
	struct FLocalSkill
	{
		const TCHAR* AssetName;
		const TCHAR* Montage;
	};

	FSoftObjectPath FindLocalCombatClass(const TCHAR* Switch, const TCHAR* Environment, bool bKnight,
		const FString& Folder, const FString& ClassAsset, TConstArrayView<FLocalSkill> Skills)
	{
		if (!LocalContentEnabled(Switch, Environment)) return {};
		const FString Family = bKnight ? TEXT("SpearShield") : TEXT("Elementalist");
		const FString Weapon = bKnight ? TEXT("SpearShield") : TEXT("Staff");
		const FString Root = TEXT("/Game/LocalRPGAnimations/") + Family + TEXT("/");
		const auto HasMontage = [&Root](const FString& Group, const FString& Name)
		{
			return FPackageName::DoesPackageExist(Root + Group + TEXT("/AM_") + Name)
				&& FPackageName::DoesPackageExist(Root + Group + TEXT("/A_") + Name);
		};
		if (!FPackageName::DoesPackageExist(Folder + ClassAsset)
			|| !FPackageName::DoesPackageExist(TEXT("/Game/Blueprints/GameData/Item/Weapons/DA_Item_Training") + Weapon)
			|| !FPackageName::DoesPackageExist(TEXT("/Game/Blueprints/Weapon/BP_Player") + Weapon)
			|| !FPackageName::DoesPackageExist(TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_") + Family)
			|| !FPackageName::DoesPackageExist(TEXT("/Game/Blueprints/Character/Player/Input/IMC_") + Weapon)
			|| !FPackageName::DoesPackageExist(Root + TEXT("Actions/DA_") + Family + TEXT("Actions"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("BS_") + Family + TEXT("NormalPack"))
			|| !FPackageName::DoesPackageExist(Root + TEXT("Directional/BS_") + Family + TEXT("DirectionalPack"))
			|| !HasMontage(TEXT("Attack"), bKnight ? TEXT("SpearShieldBasicThrust") : TEXT("FireBolt"))
			|| (bKnight && !HasMontage(TEXT("Combat"), TEXT("SpearShieldGuard")))) return {};
		for (const TCHAR* Action : { TEXT("Draw"), TEXT("Stow"), TEXT("Roll") })
			if (!HasMontage(TEXT("Actions"), Family + Action)) return {};
		// The action profile and both blend spaces reference local clips that may be absent on another machine.
		for (const TCHAR* Clip : { TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Sprint") })
			if (!FPackageName::DoesPackageExist(Root + TEXT("A_") + Family + Clip)) return {};
		for (const TCHAR* Clip : { TEXT("Start"), TEXT("Start_F"), TEXT("Air_Loop"), TEXT("End_1"), TEXT("End_Run"), TEXT("End_Walk") })
			if (!FPackageName::DoesPackageExist(Root + TEXT("Actions/A_") + Family + TEXT("Jump_") + Clip)) return {};
		for (const TCHAR* Direction : { TEXT("B"), TEXT("B_L45"), TEXT("B_R45"), TEXT("F_L45"), TEXT("F_R45"), TEXT("F_L90"), TEXT("F_R90") })
		{
			const FString Prefix = Root + TEXT("Directional/A_") + Family;
			if (!FPackageName::DoesPackageExist(Prefix + TEXT("Walk_") + Direction)
				|| !FPackageName::DoesPackageExist(Prefix + TEXT("Jogging_") + Direction)
				|| (!bKnight && !FPackageName::DoesPackageExist(Prefix + TEXT("Run_") + Direction))) return {};
		}

		for (const FLocalSkill& Skill : Skills)
		{
			if (!HasMontage(bKnight ? TEXT("Combat") : TEXT("Attack"), Skill.Montage)) return {};
			for (const TCHAR* Prefix : { TEXT("DA_Skill_"), TEXT("GA_"), TEXT("DT_") })
				if (!FPackageName::DoesPackageExist(Folder + Prefix + Skill.AssetName)) return {};
		}
		return FSoftObjectPath(Folder + ClassAsset + TEXT(".") + ClassAsset);
	}

	const FSoftObjectPath* LocalClassPath(FName ClassId)
	{
		// Probe each optional installation once, only when its class is requested.
		// An empty local path is still a gate. Only ordinary classes fall back to the asset manager.
		static const FName BowId(TEXT("BowArcher"));
		static const FName KnightId(TEXT("SpearShieldKnight"));
		static const FName ElementId(TEXT("Elementalist"));
		static const FName PilgrimId(TEXT("PilgrimCleric"));
		if (ClassId == BowId)
		{
			static const FSoftObjectPath Bow = FindLocalBowArcher();
			return &Bow;
		}
		if (ClassId == KnightId)
		{
			static const FLocalSkill Skills[] = {
				{ TEXT("SpearShieldAdvance"), TEXT("SpearShieldAdvance") },
				{ TEXT("SpearShieldCounter"), TEXT("SpearShieldCounter") },
				{ TEXT("SpearShieldFlurry"), TEXT("SpearShieldFlurry") },
				{ TEXT("SpearShieldBarrier"), TEXT("SpearShieldBarrier") }
			};
			static const FSoftObjectPath Knight = FindLocalCombatClass(TEXT("RPGEnableLocalSpearShieldKnight"),
				TEXT("PROJECT_RPG_LOCAL_SPEAR_SHIELD_KNIGHT"), true, TEXT("/Game/LocalRPGAnimations/SpearShield/Skills/"),
				TEXT("DA_Class_SpearShieldKnight"), Skills);
			return &Knight;
		}
		if (ClassId == ElementId)
		{
			static const FLocalSkill Skills[] = {
				{ TEXT("ElementalistFrostWave"), TEXT("FrostWave") },
				{ TEXT("ElementalistFireZone"), TEXT("FireZone") },
				{ TEXT("ElementalistIceSpear"), TEXT("IceSpear") }
			};
			static const FSoftObjectPath Element = FindLocalCombatClass(TEXT("RPGEnableLocalElementalist"),
				TEXT("PROJECT_RPG_LOCAL_ELEMENTALIST"), false, TEXT("/Game/LocalRPGAnimations/Elementalist/Skills/"),
				TEXT("DA_Class_Elementalist"), Skills);
			return &Element;
		}
		if (ClassId == PilgrimId)
		{
			static const FLocalSkill Skills[] = {
				{ TEXT("PilgrimMercy"), TEXT("FireZone") },
				{ TEXT("PilgrimGuardianBell"), TEXT("FrostWave") },
				{ TEXT("PilgrimJudgment"), TEXT("IceSpear") }
			};
			static const FSoftObjectPath Pilgrim = FindLocalCombatClass(TEXT("RPGEnableLocalPilgrimCleric"),
				TEXT("PROJECT_RPG_LOCAL_PILGRIM_CLERIC"), false, TEXT("/Game/LocalRPGAnimations/PilgrimCleric/"),
				TEXT("DA_Class_PilgrimCleric"), Skills);
			return &Pilgrim;
		}
		return nullptr;
	}
}

bool URPGPlayerClassLoader::IsClassAvailableForCreation(FName ClassId)
{
	const FSoftObjectPath* Local = LocalClassPath(ClassId);
	return !ClassId.IsNone() && (!Local || Local->IsValid());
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
	const FSoftObjectPath* Local = LocalClassPath(ClassId.PrimaryAssetName);
	const auto Path = Local ? *Local : UAssetManager::Get().GetPrimaryAssetPath(ClassId);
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
