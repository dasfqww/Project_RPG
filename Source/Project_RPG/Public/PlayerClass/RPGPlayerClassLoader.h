#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RPGPlayerClassLoader.generated.h"

class URPGPlayerClassDefinition;
struct FStreamableHandle;

/** One in-flight stream per job. Only consumers retain completed definitions. */
UCLASS()
class PROJECT_RPG_API URPGPlayerClassLoader final : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	DECLARE_DELEGATE_OneParam(FOnLoaded, URPGPlayerClassDefinition*);

	/** Bind a UObject callback. A new request replaces this consumer's previous subscription. */
	void Request(FPrimaryAssetId ClassId, FOnLoaded Callback);
	void Cancel(const UObject* Consumer);
	virtual void Deinitialize() override;

private:
	struct FPending
	{
		uint64 Serial = 0;
		TSharedPtr<FStreamableHandle> Handle;
		TArray<FOnLoaded> Consumers;
	};
	void Finish(FPrimaryAssetId ClassId, uint64 Serial);
	TMap<FPrimaryAssetId, FPending> Pending;
	uint64 NextSerial = 0;
	bool bShuttingDown = false;
};
