#pragma once

#include "GameplayCueManager.h"
#include "RPGGameplayCueManager.generated.h"

/** Index cue tags at startup. Let GAS resolve the cosmetic class on first dispatch. */
UCLASS(Config = Game)
class PROJECT_RPG_API URPGGameplayCueManager : public UGameplayCueManager
{
	GENERATED_BODY()

public:
	static URPGGameplayCueManager* Get();

	virtual bool ShouldAsyncLoadRuntimeObjectLibraries() const override { return false; }
	virtual bool ShouldSyncLoadRuntimeObjectLibraries() const override { return false; }
	virtual bool ShouldSyncLoadMissingGameplayCues() const override { return false; }
	virtual bool ShouldAsyncLoadMissingGameplayCues() const override { return true; }
protected:
	virtual TSharedPtr<FStreamableHandle> InitObjectLibrary(FGameplayCueObjectLibrary& Library) override;

private:
	/** Critical combat warnings must not wait for the first attack to start streaming. */
	UPROPERTY(Config)
	TArray<FName> WarningCueTags;

	TSharedPtr<FStreamableHandle> WarningCues;
};
