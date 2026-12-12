#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RPGSkillCatalogSubsystem.generated.h"

class URPGSkillDefinition;
struct FStreamableHandle;

/**
 * Explicit full-catalog discovery for diagnostics. Gameplay and UI resolve
 * skills from the restored class and must not pin unrelated definitions.
 */
UCLASS()
class PROJECT_RPG_API URPGSkillCatalogSubsystem
	: public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Starts the shared async load. Concurrent callers are coalesced. */
	void RequestSkillDefinitions(FSimpleDelegate OnReady = FSimpleDelegate());

	UFUNCTION(BlueprintPure, Category = "RPG|Skill|Catalog")
	bool IsCatalogReady() const { return bCatalogReady; }

	bool HasRequestedDefinitions() const { return bLoadInProgress || bCatalogReady; }

	/** Returns definitions in deterministic SkillTag order. */
	UFUNCTION(BlueprintPure, Category = "RPG|Skill|Catalog")
	TArray<URPGSkillDefinition*> GetSkillDefinitions() const;

	UFUNCTION(BlueprintPure, Category = "RPG|Skill|Catalog")
	URPGSkillDefinition* FindSkillDefinition(FGameplayTag SkillTag) const;

private:
	void HandleDefinitionsLoaded();
	void FinishRequest();

	UPROPERTY(Transient)
	TArray<TObjectPtr<URPGSkillDefinition>> CachedDefinitions;

	TArray<FPrimaryAssetId> PendingAssetIds;
	TArray<FSimpleDelegate> PendingCallbacks;
	TSharedPtr<FStreamableHandle> LoadHandle;
	bool bLoadInProgress = false;
	bool bCatalogReady = false;
};
