#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RPGPlayerClassLoader.generated.h"

class URPGPlayerClassDefinition;
struct FStreamableHandle;

/** Dropping the last lease releases the asset even when streaming is still pending. */
struct PROJECT_RPG_API FRPGSkillAssetLease
{
	explicit FRPGSkillAssetLease(TSharedPtr<FStreamableHandle> InHandle) : Handle(MoveTemp(InHandle)) {}
	~FRPGSkillAssetLease();

private:
	TSharedPtr<FStreamableHandle> Handle;
};

/** One in-flight stream per job. Only consumers retain completed definitions. */
UCLASS()
class PROJECT_RPG_API URPGPlayerClassLoader final : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	DECLARE_DELEGATE_OneParam(FOnLoaded, URPGPlayerClassDefinition*);

	/** Additional local content gate for an option already offered by the server. Takes the short primary asset name. */
	static bool IsClassAvailableForCreation(FName ClassId);

	/** Bind a UObject callback. A new request replaces this consumer's previous subscription. */
	void Request(FPrimaryAssetId ClassId, FOnLoaded Callback);
	void Cancel(const UObject* Consumer);
	enum class EAssetUse : uint8 { Presentation, CastTiming };
	TSharedPtr<FRPGSkillAssetLease> AcquireSkillAsset(const FSoftObjectPath& Path, EAssetUse Use = EAssetUse::Presentation);
	virtual void Deinitialize() override;

private:
	struct FPending
	{
		uint64 Serial = 0;
		FSoftObjectPath Path;
		TSharedPtr<FStreamableHandle> Handle;
		TArray<FOnLoaded> Consumers;
	};
	void Finish(FPrimaryAssetId ClassId, uint64 Serial);
	TMap<FPrimaryAssetId, FPending> Pending;
	TMap<FSoftObjectPath, TWeakPtr<FRPGSkillAssetLease>> SkillAssets;
	uint64 NextSerial = 0;
	bool bShuttingDown = false;
};
