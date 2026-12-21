#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RPGBossPatternDefinition.generated.h"

class URPGBossGameplayAbility;
class URPGBossTelegraphedStrikeAbility;

UENUM(BlueprintType)
enum class ERPGBossTelegraphPolicy : uint8 { Inherit, Show, Hide };

UENUM(BlueprintType)
enum class ERPGBossPatternSelection : uint8 { Priority, Random, Sequence, Weighted };

/** Extend with typed mechanic settings; each ability explicitly validates the types it supports. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class PROJECT_RPG_API URPGBossPatternSettings : public UObject
{
	GENERATED_BODY()
};

/** An entry identity is independent of its reusable GA class and presentation ActionTag. */
USTRUCT(BlueprintType)
struct PROJECT_RPG_API FRPGBossPatternDefinition
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") FGameplayTag PatternId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") TSubclassOf<URPGBossGameplayAbility> AbilityClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") ERPGBossTelegraphPolicy TelegraphPolicy = ERPGBossTelegraphPolicy::Inherit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Instanced, Category = "Boss") TObjectPtr<URPGBossPatternSettings> Settings;

	/** Optional fixed-frame area strikes after AbilityClass. No re-aim, path request or new target between steps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Combo")
	TArray<TSubclassOf<URPGBossTelegraphedStrikeAbility>> FollowUpStrikes;

	/** Allow GAS-eligible ranged actions to interrupt approach before reaching melee distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Selection")
	bool bCanStartDuringApproach = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Selection", meta = (ClampMin = "0.01"))
	float Weight = 1.f;

	/** Soft spacing measured from successful completion. GAS cooldowns are always mandatory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Selection", meta = (ClampMin = "0", Units = "s"))
	float RepeatDelaySeconds = 0.f;

	bool IsConfigured() const;
	bool Validate(FText& OutError) const;
	bool ShouldShowTelegraph(bool bDefault) const;
};

/** Server activation snapshot. Never a mutable pointer back into an authored asset. */
USTRUCT()
struct PROJECT_RPG_API FRPGBossPatternExecution
{
	GENERATED_BODY()
	UPROPERTY() FGameplayTag PatternId;
	UPROPERTY() bool bShowTelegraph = true;
	UPROPERTY() TObjectPtr<URPGBossPatternSettings> Settings;
	bool bFixedChain = false;
	bool bContinuation = false;
	FTransform AttackFrame = FTransform::Identity;
};
