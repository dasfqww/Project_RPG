// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AttributeSet.h"
#include "Engine/DataTable.h"
#include "Type/RPGStructTypes.h"
#include "Skill/RPGSkillRuntimeTypes.h"
#include "RPGSkillDefinition.generated.h"

class URPGSkillAction;
class URPGSkillExecutionPolicy;
class URPGSkillTargetingPolicy;
class UAnimMontage;
class UNiagaraSystem;
class FDataValidationContext;

/**
 * 상태에 따라 변경될 스킬 데이터를 정의하는 구조체
 */
USTRUCT(BlueprintType)
struct FSkillModeOverride
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FGameplayTag RequiredStateTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UTexture2D* NewIcon = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	UAnimMontage* NewMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TSubclassOf<URPGSkillAction> NewActionClass = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TSubclassOf<URPGSkillExecutionPolicy> NewExecutionPolicyClass = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		meta = (BaseStruct = "/Script/Project_RPG.RPGSkillExecutionConfig"))
	FInstancedStruct NewExecutionConfig;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TSubclassOf<URPGSkillTargetingPolicy> NewTargetingPolicyClass = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		meta = (BaseStruct = "/Script/Project_RPG.RPGSkillTargetingConfig"))
	FInstancedStruct NewTargetingConfig;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float DamageMultiplier = 1.0f;
};

/**
 * 스킬 연마 티어 그룹 (3-3-2 구조)
 */
USTRUCT(BlueprintType, meta = (DisplayName = "스킬 연마 단계"))
struct FRPGSkillRefinementTier
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TArray<FRPGSkillRefinementOption> Options;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	int32 RequiredSkillLevel = 4;
};

/**
 * URPGSkillDefinition
 */
UCLASS(BlueprintType, Const)
class PROJECT_RPG_API URPGSkillDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()
	
public:
	static const FPrimaryAssetType PrimaryAssetType;
	static FPrimaryAssetId MakePrimaryAssetIdForTag(
		const FGameplayTag& InSkillTag);

	URPGSkillDefinition(
		const FObjectInitializer& ObjectInitializer =
			FObjectInitializer::Get());

	/** Stable tag-based identity used by the skill catalog and save data. */
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

#if WITH_EDITOR
	/** Reject invalid policy/config pairings before the asset reaches runtime. */
	virtual EDataValidationResult IsDataValid(
		FDataValidationContext& Context) const override;
#endif

	/** Build the immutable configuration consumed during one activation. */
	void BuildRuntimeSpec(AActor* InActor, const FRPGSkillSaveData& SaveData,
		FRPGSkillRuntimeSpec& OutSpec) const;

	/** Base UI icon, with the same data-table precedence as the runtime spec. */
	UTexture2D* GetBaseIcon() const;

	/** Quick-slot preview including the current mode, without constructing an activation. */
	UTexture2D* GetIconForContext(AActor* InActor) const;

	/** Progression rules authored by this definition, shared by UI and server. */
	int32 ClampSkillLevel(int32 RequestedLevel) const;
	bool ResolveSavedRefinement(int32 RequiredSkillLevel, FName PersistenceId,
		int32& OutTierIndex, int32& OutOptionIndex) const;
	bool IsRefinementSelectionAllowed(
		int32 SkillLevel,
		int32 TierIndex,
		int32 OptionIndex) const;
	void NormalizeSaveData(FRPGSkillSaveData& InOutSaveData) const;

	// 현재 캐릭터 상태와 선택된 스킬 연마에 맞는 데이터를 반환
	void GetSkillDataForContext(AActor* InActor, const TArray<int32>& SelectedRefinements, UTexture2D*& OutIcon, UAnimMontage*& OutMontage, TSubclassOf<URPGSkillAction>& OutActionClass) const;

	// ---------------------------------------------------
	// 1. 기본 설정 및 데이터 테이블 연동
	// ---------------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config")
	FDataTableRowHandle SkillDataHandle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config")
	FText SkillName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config")
	UTexture2D* SkillIcon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config")
	FGameplayTag SkillTag;

	/** Explicit identity classification. Execution policy and skill names do not imply rage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	bool bGreatSwordRageSkill = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity", meta = (ClampMin = "0.01", ClampMax = "100"))
	float GreatSwordRageCost = 50.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity", meta = (ClampMin = "1.0"))
	float GreatSwordRageDamageMultiplier = 1.15f;

	// ---------------------------------------------------
	// 2. 동작 로직 및 비주얼
	// ---------------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action")
	TSubclassOf<URPGSkillAction> DefaultActionClass;

	/** New execution path. Legacy ActionClass remains available during asset migration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Execution")
	TSubclassOf<URPGSkillExecutionPolicy> DefaultExecutionPolicyClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Execution",
		meta = (BaseStruct = "/Script/Project_RPG.RPGSkillExecutionConfig"))
	FInstancedStruct DefaultExecutionConfig;

	/** Third-person aim selection, intentionally independent from input timing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Targeting")
	TSubclassOf<URPGSkillTargetingPolicy> DefaultTargetingPolicyClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Targeting",
		meta = (BaseStruct = "/Script/Project_RPG.RPGSkillTargetingConfig"))
	FInstancedStruct DefaultTargetingConfig;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UAnimMontage> SkillMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UNiagaraSystem> SkillVFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cooldown")
	float BaseCooldown = 1.0f;

	/** Once per approved target/activation, independent from damage and hit count. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Contribution")
	FRPGCombatContributionAmounts Contributions;

	/** None uses ordinary approved hits. Otherwise only a native finisher notify in this section contributes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Contribution")
	FName ContributionHitSection = NAME_None;

	/** Spatial targeting shared with AI and boss pattern execution. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Targeting")
	FRPGHitQueryProfile TargetingProfile;

	/** Server-only limits consumed by safe BP hit, damage, and movement nodes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Security",
		meta = (ShowOnlyInnerProperties))
	FRPGSkillSecurityProfile SecurityProfile;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	ERPGAttackHitReactionPolicy HitReactionPolicy = ERPGAttackHitReactionPolicy::Legacy;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat", meta=(ClampMin="0", ClampMax="10", Units="s"))
	float StunDuration = 0.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FRPGKnockbackSettings Knockback;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Combat")
	FRPGSlowSettings Slow;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Status")
	FRPGBurnSettings Burn;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Status")
	FRPGDefenseReductionSettings DefenseReduction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Status")
	FRPGDamageTakenIncreaseSettings DamageTakenIncrease;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Status")
	FRPGAdditionalDebuffSettings AdditionalDebuffs;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Control")
	FRPGStaggerSettings Stagger;
	/** Begins after a successful skill commit and ends with this execution. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Combat")
	FRPGCombatImmunitySettings ActivationImmunities;

	// ---------------------------------------------------
	// 3. 변이 및 스킬 연마
	// ---------------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Overrides")
	TArray<FSkillModeOverride> ModeOverrides;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "스킬 연마", meta = (DisplayName = "연마 단계"))
	TArray<FRPGSkillRefinementTier> RefinementTiers;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Config")
	int32 MaxSkillLevel = 12;

protected:
	/** Derived legacy definitions can translate their authored fields into the new runtime shape. */
	virtual void ApplyDefinitionExecutionDefaults(FRPGSkillRuntimeSpec& OutSpec) const;
};
