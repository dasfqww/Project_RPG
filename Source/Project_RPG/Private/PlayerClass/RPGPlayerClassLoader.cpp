#include "PlayerClass/RPGPlayerClassLoader.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"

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
	const auto Path = UAssetManager::Get().GetPrimaryAssetPath(ClassId);
	if (!Path.IsValid())
	{
		Callback.ExecuteIfBound(nullptr);
		return;
	}

	const uint64 Serial = ++NextSerial;
	auto& Entry = Pending.Add(ClassId);
	Entry.Serial = Serial;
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
	auto* Definition = Cast<URPGPlayerClassDefinition>(UAssetManager::Get().GetPrimaryAssetObject(ClassId));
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
