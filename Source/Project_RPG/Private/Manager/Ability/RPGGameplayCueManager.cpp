#include "Manager/Ability/RPGGameplayCueManager.h"
#include "AbilitySystemGlobals.h"
#include "GameplayCueSet.h"

URPGGameplayCueManager* URPGGameplayCueManager::Get()
{
	return Cast<URPGGameplayCueManager>(UAbilitySystemGlobals::Get().GetGameplayCueManager());
}

TSharedPtr<FStreamableHandle> URPGGameplayCueManager::InitObjectLibrary(FGameplayCueObjectLibrary& Library)
{
	auto DefaultHandle = Super::InitObjectLibrary(Library);
	if (&Library != &RuntimeGameplayCueObjectLibrary || IsRunningDedicatedServer() || IsRunningCommandlet())
		return DefaultHandle;

	TArray<FSoftObjectPath> Paths;
	if (Library.CueSet)
	{
		for (const auto& Cue : Library.CueSet->GameplayCueData)
		{
			if (WarningCueTags.Contains(Cue.GameplayCueTag.GetTagName()) && Cue.GameplayCueNotifyObj.IsValid())
				Paths.AddUnique(Cue.GameplayCueNotifyObj);
		}
	}

	// Rebuilding the registry replaces the previous handle, including during PIE.
	WarningCues = Paths.IsEmpty() ? nullptr : StreamableManager.RequestAsyncLoad(MoveTemp(Paths));
	return WarningCues;
}
