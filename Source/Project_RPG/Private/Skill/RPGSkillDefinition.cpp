#include "Skill/RPGSkillDefinition.h"
#include "Combat/RPGCombatControlTypes.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "DataTable/SkillData.h"
#include "GameFramework/Actor.h"
#include "NiagaraSystem.h"
#include "Skill/RPGSkillAction.h"
#include "Skill/RPGSkillExecutionPolicy.h"
#include "Skill/RPGSkillTargetingTypes.h"
#include "Skill/RPGSkillTargetingPolicy.h"

#if WITH_EDITOR
#include "Combat/HitQuery/RPGHitQueryTypes.h"
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSkillDefinition)

const FPrimaryAssetType URPGSkillDefinition::PrimaryAssetType(
	TEXT("RPGSkillDefinition"));

namespace
{
UTexture2D* ResolveBaseSkillIcon(UTexture2D* DefaultIcon, const FRPGSkillDataTable* Row)
{
	return Row && Row->SkillIcon ? Row->SkillIcon.Get() : DefaultIcon;
}

const FSkillModeOverride* FindActiveSkillMode(AActor* Actor, const TArray<FSkillModeOverride>& Modes)
{
	if (!Actor || Modes.IsEmpty()) return nullptr;
	const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Actor);
	return ASC ? Modes.FindByPredicate([ASC](const FSkillModeOverride& Mode)
	{
		return Mode.RequiredStateTag.IsValid() && ASC->HasMatchingGameplayTag(Mode.RequiredStateTag);
	}) : nullptr;
}
}

URPGSkillDefinition::URPGSkillDefinition(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultTargetingPolicyClass =
		URPGSkillTargetingPolicy_CameraDirection::StaticClass();

	FRPGSkillCameraDirectionTargetingConfig CameraTargetingConfig;
	CameraTargetingConfig.bFlattenAimDirection = true;
	DefaultTargetingConfig.InitializeAs<
		FRPGSkillCameraDirectionTargetingConfig>(CameraTargetingConfig);
}

FPrimaryAssetId URPGSkillDefinition::GetPrimaryAssetId() const
{
	const FPrimaryAssetId StableId = MakePrimaryAssetIdForTag(SkillTag);
	return StableId.IsValid()
		? StableId
		: FPrimaryAssetId(PrimaryAssetType, GetFName());
}

FPrimaryAssetId URPGSkillDefinition::MakePrimaryAssetIdForTag(
	const FGameplayTag& InSkillTag)
{
	return InSkillTag.IsValid()
		? FPrimaryAssetId(PrimaryAssetType, InSkillTag.GetTagName())
		: FPrimaryAssetId();
}

#if WITH_EDITOR
EDataValidationResult URPGSkillDefinition::IsDataValid(
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (Result != EDataValidationResult::Invalid)
	{
		Result = EDataValidationResult::Valid;
	}
	const auto Fail = [&Context, &Result](const FText& Message)
	{
		Context.AddError(Message);
		Result = EDataValidationResult::Invalid;
	};

	if (bGreatSwordRageSkill && (!FMath::IsFinite(GreatSwordRageCost) || GreatSwordRageCost <= 0.f
		|| GreatSwordRageCost > 100.f || !FMath::IsFinite(GreatSwordRageDamageMultiplier) || GreatSwordRageDamageMultiplier < 1.f))
	{
		Fail(FText::FromString(TEXT("Rage skills require a finite cost in (0, 100] and damage multiplier >= 1.")));
	}
	if (!SkillTag.IsValid())
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidSkillTag",
			"Skill Tag must be valid."));
	}
	if (SkillName.IsEmpty())
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "EmptySkillName",
			"Skill Name cannot be empty."));
	}
	if (!SkillMontage)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "MissingSkillMontage",
			"Skill Montage must be assigned."));
	}
	if (!FMath::IsFinite(BaseCooldown) || BaseCooldown < 1.0f)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidBaseCooldown",
			"Base Cooldown must be finite and at least one second."));
	}
	if (MaxSkillLevel < 1)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidMaxSkillLevel",
			"Max Skill Level must be at least one."));
	}

	FRPGSkillRuntimeSpec RuntimeSpec;
	FRPGSkillSaveData SaveData;
	SaveData.SkillLevel = 1;
	BuildRuntimeSpec(nullptr, SaveData, RuntimeSpec);

	if (!DefaultExecutionPolicyClass)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "MissingExecutionPolicy",
			"Default Execution Policy Class must be assigned."));
	}
	else if (DefaultExecutionPolicyClass->HasAnyClassFlags(CLASS_Abstract))
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "AbstractExecutionPolicy",
			"Default Execution Policy Class cannot be abstract."));
	}
	else
	{
		const URPGSkillExecutionPolicy* Policy =
			DefaultExecutionPolicyClass->GetDefaultObject<
				URPGSkillExecutionPolicy>();
		FText ValidationError;
		const bool bConfigValid = Policy &&
			Policy->ValidateExecutionConfig(
				RuntimeSpec.ExecutionConfig, ValidationError);
		const bool bRuntimeSpecValid = bConfigValid &&
			Policy->ValidateRuntimeSpecData(RuntimeSpec, ValidationError);
		if (!bRuntimeSpecValid)
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidExecutionData",
					"Default execution data is invalid: {0}"),
				ValidationError.IsEmpty()
					? NSLOCTEXT("RPGSkillDefinition", "UnavailableExecutionPolicy",
						"policy is unavailable")
					: ValidationError));
		}
	}

	if (!DefaultTargetingPolicyClass)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "MissingTargetingPolicy",
			"Default Targeting Policy Class must be assigned."));
	}
	else if (DefaultTargetingPolicyClass->HasAnyClassFlags(CLASS_Abstract))
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "AbstractTargetingPolicy",
			"Default Targeting Policy Class cannot be abstract."));
	}
	else
	{
		const URPGSkillTargetingPolicy* Policy =
			DefaultTargetingPolicyClass->GetDefaultObject<
				URPGSkillTargetingPolicy>();
		FText ValidationError;
		if (!Policy ||
			!Policy->ValidateTargetingConfig(
				DefaultTargetingConfig, ValidationError))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidTargetingData",
					"Default targeting data is invalid: {0}"),
				ValidationError.IsEmpty()
					? NSLOCTEXT("RPGSkillDefinition", "UnavailableTargetingPolicy",
						"policy is unavailable")
					: ValidationError));
		}
	}

	const auto ValidateExecutionOverride =
		[&RuntimeSpec, &Fail](
			const TSubclassOf<URPGSkillExecutionPolicy> PolicyOverride,
			const FInstancedStruct& ConfigOverride,
			const UAnimMontage* MontageOverride,
			const FText& Label)
	{
		FRPGSkillRuntimeSpec Candidate = RuntimeSpec;
		if (PolicyOverride)
		{
			Candidate.ExecutionPolicyClass = PolicyOverride;
			Candidate.ExecutionConfig = ConfigOverride;
		}
		else if (ConfigOverride.IsValid())
		{
			Candidate.ExecutionConfig = ConfigOverride;
		}
		if (MontageOverride)
		{
			Candidate.Montage = const_cast<UAnimMontage*>(MontageOverride);
		}

		const UClass* PolicyClass = Candidate.ExecutionPolicyClass.Get();
		if (!PolicyClass || PolicyClass->HasAnyClassFlags(CLASS_Abstract))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidOverrideExecutionClass",
					"{0} resolves to a missing or abstract execution policy."),
				Label));
			return;
		}

		const URPGSkillExecutionPolicy* Policy =
			PolicyClass->GetDefaultObject<URPGSkillExecutionPolicy>();
		FText ValidationError;
		if (!Policy ||
			!Policy->ValidateExecutionConfig(
				Candidate.ExecutionConfig, ValidationError) ||
			!Policy->ValidateRuntimeSpecData(Candidate, ValidationError))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidExecutionOverride",
					"{0} execution override is invalid: {1}"),
				Label,
				ValidationError.IsEmpty()
					? NSLOCTEXT("RPGSkillDefinition", "UnavailableOverrideExecution",
						"policy is unavailable")
					: ValidationError));
		}
	};

	const auto ValidateTargetingOverride =
		[&RuntimeSpec, &Fail](
			const TSubclassOf<URPGSkillTargetingPolicy> PolicyOverride,
			const FInstancedStruct& ConfigOverride,
			const FText& Label)
	{
		FRPGSkillRuntimeSpec Candidate = RuntimeSpec;
		if (PolicyOverride)
		{
			Candidate.TargetingPolicyClass = PolicyOverride;
			Candidate.TargetingConfig = ConfigOverride;
		}
		else if (ConfigOverride.IsValid())
		{
			Candidate.TargetingConfig = ConfigOverride;
		}

		const UClass* PolicyClass = Candidate.TargetingPolicyClass.Get();
		if (!PolicyClass || PolicyClass->HasAnyClassFlags(CLASS_Abstract))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidOverrideTargetingClass",
					"{0} resolves to a missing or abstract targeting policy."),
				Label));
			return;
		}

		const URPGSkillTargetingPolicy* Policy =
			PolicyClass->GetDefaultObject<URPGSkillTargetingPolicy>();
		FText ValidationError;
		if (!Policy ||
			!Policy->ValidateTargetingConfig(
				Candidate.TargetingConfig, ValidationError))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidTargetingOverride",
					"{0} targeting override is invalid: {1}"),
				Label,
				ValidationError.IsEmpty()
					? NSLOCTEXT("RPGSkillDefinition", "UnavailableOverrideTargeting",
						"policy is unavailable")
					: ValidationError));
		}
	};

	if (!FRPGHitQueryMath::IsShapeValid(TargetingProfile.Shape))
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidHitQueryShape",
			"Targeting Profile contains an invalid hit-query shape."));
	}
	if (TargetingProfile.Filter.MaxResults < 0)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidHitQueryLimit",
			"Targeting Profile Max Results cannot be negative."));
	}

	FString SecurityReason;
	if (!RPGHitReaction::IsValidPolicy(HitReactionPolicy))
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidHitReaction", "Invalid attack hit reaction policy."));
	}
	if (!RPGCombatControl::IsValidStunDuration(StunDuration))
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidStunDuration", "Stun duration must be zero or between 0.05 and 10 seconds."));
	if (!Knockback.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidKnockback", "Displacement requires 0-1000 cm distance; horizontal duration 0.1-2 s and speed <=2500 cm/s. Airborne height is 0 (off) or 50-600 cm; down duration 0.1-4 s and get-up duration 0.1-3 s."));
	if (!Contributions.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidContributions", "Combat contribution amounts must be finite and between zero and 1000."));
	if (!Stagger.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidStagger", "Stagger duration must be zero or 0.05-2 seconds."));
	if (!AdditionalDebuffs.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidAdditionalDebuffs", "Invalid poison, bleed, silence or root settings."));
	if (!DamageTakenIncrease.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidDamageTakenIncrease", "Damage taken increase must be zero or 1-100 percent; duration must be 0.05-30 seconds."));
	if (!DefenseReduction.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidDefenseReduction", "Defense reduction must be zero or 1-80 percent; duration must be 0.05-30 seconds."));
	if (!Burn.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidBurn", "Burn needs integer damage 0-10000, interval 0.5-5 seconds and duration greater than interval up to 30 seconds."));
	if (!Slow.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidSlow", "Slow percent must be zero or 5-90; duration must be 0.05-30 seconds."));
	if (!ActivationImmunities.IsValid())
		Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidImmunities", "Activation immunity flags contain an unsupported value."));
	if (!SecurityProfile.IsValid(&SecurityReason))
	{
		Fail(FText::Format(
			NSLOCTEXT("RPGSkillDefinition", "InvalidSecurityProfile",
				"Security Profile is invalid: {0}"),
			FText::FromString(SecurityReason)));
	}
	else if (TargetingProfile.Filter.MaxResults > 0 &&
		TargetingProfile.Filter.MaxResults >
			SecurityProfile.MaximumTargetsPerQuery)
	{
		Fail(NSLOCTEXT("RPGSkillDefinition", "QueryExceedsSecurityLimit",
			"Targeting Profile Max Results cannot exceed the security "
			"Maximum Targets Per Query."));
	}

	for (int32 TierIndex = 0; TierIndex < RefinementTiers.Num(); ++TierIndex)
	{
		const FRPGSkillRefinementTier& Tier = RefinementTiers[TierIndex];
		if (Tier.RequiredSkillLevel < 1 ||
			Tier.RequiredSkillLevel > MaxSkillLevel)
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidTripodLevel",
					"Tripod tier {0} has a required level outside the "
					"skill's level range."),
				FText::AsNumber(TierIndex + 1)));
		}

		TSet<FName> PersistenceIds;
		for (int32 OptionIndex = 0;
			OptionIndex < Tier.Options.Num(); ++OptionIndex)
		{
			const FRPGSkillRefinementOption& Option = Tier.Options[OptionIndex];
			if (!FMath::IsFinite(Option.CooldownReductionSeconds) || Option.CooldownReductionSeconds < 0.0f)
				Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidTripodCooldownReduction",
					"Tripod cooldown reduction must be finite, nonnegative seconds."));
			if (!Option.PersistenceId.IsNone())
			{
				if (PersistenceIds.Contains(Option.PersistenceId))
					Fail(NSLOCTEXT("RPGSkillDefinition", "DuplicateTripodPersistenceId",
						"Tripod persistence IDs must be unique within a tier."));
				PersistenceIds.Add(Option.PersistenceId);
			}
			const FText OptionLabel = FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "TripodOptionLabel",
					"Tripod tier {0}, option {1}"),
				FText::AsNumber(TierIndex + 1),
				FText::AsNumber(OptionIndex + 1));
			if (Option.OverrideExecutionPolicyClass ||
				Option.OverrideExecutionConfig.IsValid() ||
				Option.OverrideMontage)
			{
				ValidateExecutionOverride(
					Option.OverrideExecutionPolicyClass,
					Option.OverrideExecutionConfig,
					Option.OverrideMontage,
					OptionLabel);
			}
			if (Option.OverrideTargetingPolicyClass ||
				Option.OverrideTargetingConfig.IsValid())
			{
				ValidateTargetingOverride(
					Option.OverrideTargetingPolicyClass,
					Option.OverrideTargetingConfig,
					OptionLabel);
			}
			for (const FRPGSkillModifier& Modifier : Option.StatModifiers)
			{
				if (!Modifier.StatTag.IsValid() ||
					!FMath::IsFinite(Modifier.ScalarValue) ||
					((Modifier.StatTag == FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.Radius"), false)
						|| Modifier.StatTag == FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.MovementDistance"), false)
						|| Modifier.StatTag == FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.StaggerContribution"), false)
						|| Modifier.StatTag == FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.PartBreakContribution"), false))
						&& Modifier.ScalarValue <= 0.f))
				{
					Fail(FText::Format(
						NSLOCTEXT("RPGSkillDefinition", "InvalidTripodModifier",
							"Tripod tier {0}, option {1} contains an invalid "
							"stat modifier."),
						FText::AsNumber(TierIndex + 1),
						FText::AsNumber(OptionIndex + 1)));
				}
				if (Modifier.StatTag == FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.MovementDistance"), false))
				{
					FRPGSkillRuntimeSpec MovementProbe;
					MovementProbe.SecurityProfile = SecurityProfile;
					MovementProbe.StatScalars.Add(Modifier.StatTag, Modifier.ScalarValue);
					float MovementScale = 1.f;
					if (!MovementProbe.TryGetMontageMovementScale(MovementScale))
						Fail(NSLOCTEXT("RPGSkillDefinition", "InvalidMovementScalarProfile",
							"Movement-distance choices require a positive scalar and bounded movement authorization."));
				}
			}
		}
	}

	TSet<FGameplayTag> ModeStateTags;
	for (int32 OverrideIndex = 0;
		OverrideIndex < ModeOverrides.Num(); ++OverrideIndex)
	{
		const FSkillModeOverride& Override = ModeOverrides[OverrideIndex];
		const FText OverrideLabel = FText::Format(
			NSLOCTEXT("RPGSkillDefinition", "ModeOverrideLabel",
				"Mode override {0}"),
			FText::AsNumber(OverrideIndex + 1));
		if (!Override.RequiredStateTag.IsValid())
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidModeStateTag",
					"{0} requires a valid state tag."),
				OverrideLabel));
		}
		else if (ModeStateTags.Contains(Override.RequiredStateTag))
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "DuplicateModeStateTag",
					"{0} duplicates an earlier required state tag."),
				OverrideLabel));
		}
		ModeStateTags.Add(Override.RequiredStateTag);

		if (!FMath::IsFinite(Override.DamageMultiplier) ||
			Override.DamageMultiplier < 0.0f)
		{
			Fail(FText::Format(
				NSLOCTEXT("RPGSkillDefinition", "InvalidModeDamageMultiplier",
					"{0} has an invalid damage multiplier."),
				OverrideLabel));
		}
		if (Override.NewExecutionPolicyClass ||
			Override.NewExecutionConfig.IsValid() ||
			Override.NewMontage)
		{
			ValidateExecutionOverride(
				Override.NewExecutionPolicyClass,
				Override.NewExecutionConfig,
				Override.NewMontage,
				OverrideLabel);
		}
		if (Override.NewTargetingPolicyClass ||
			Override.NewTargetingConfig.IsValid())
		{
			ValidateTargetingOverride(
				Override.NewTargetingPolicyClass,
				Override.NewTargetingConfig,
				OverrideLabel);
		}
	}

	return Result == EDataValidationResult::Invalid
		? EDataValidationResult::Invalid
		: EDataValidationResult::Valid;
}
#endif

bool URPGSkillDefinition::ResolveSavedRefinement(const int32 RequiredSkillLevel, const FName PersistenceId,
	int32& OutTierIndex, int32& OutOptionIndex) const
{
	OutTierIndex = OutOptionIndex = INDEX_NONE;
	if (PersistenceId.IsNone()) return false;
	int32 MatchingTier = INDEX_NONE;
	for (int32 Tier = 0; Tier < RefinementTiers.Num(); ++Tier)
	{
		if (RefinementTiers[Tier].RequiredSkillLevel != RequiredSkillLevel) continue;
		if (MatchingTier != INDEX_NONE) return false;
		MatchingTier = Tier;
	}
	if (MatchingTier == INDEX_NONE) return false;
	int32 MatchingOption = INDEX_NONE;
	for (int32 Option = 0; Option < RefinementTiers[MatchingTier].Options.Num(); ++Option)
	{
		if (RefinementTiers[MatchingTier].Options[Option].PersistenceId != PersistenceId) continue;
		if (MatchingOption != INDEX_NONE) return false;
		MatchingOption = Option;
	}
	if (MatchingOption == INDEX_NONE) return false;
	OutTierIndex = MatchingTier;
	OutOptionIndex = MatchingOption;
	return true;
}

int32 URPGSkillDefinition::ClampSkillLevel(
	const int32 RequestedLevel) const
{
	return FMath::Clamp(RequestedLevel, 1, FMath::Max(1, MaxSkillLevel));
}

bool URPGSkillDefinition::IsRefinementSelectionAllowed(
	const int32 SkillLevel,
	const int32 TierIndex,
	const int32 OptionIndex) const
{
	if (!RefinementTiers.IsValidIndex(TierIndex) || OptionIndex < INDEX_NONE)
	{
		return false;
	}
	if (OptionIndex == INDEX_NONE)
	{
		return true;
	}

	const FRPGSkillRefinementTier& Tier = RefinementTiers[TierIndex];
	return ClampSkillLevel(SkillLevel) >= Tier.RequiredSkillLevel &&
		Tier.Options.IsValidIndex(OptionIndex);
}

void URPGSkillDefinition::NormalizeSaveData(
	FRPGSkillSaveData& InOutSaveData) const
{
	InOutSaveData.SkillLevel = ClampSkillLevel(InOutSaveData.SkillLevel);
	while (InOutSaveData.SelectedRefinementIndices.Num() < RefinementTiers.Num())
	{
		InOutSaveData.SelectedRefinementIndices.Add(INDEX_NONE);
	}
	if (InOutSaveData.SelectedRefinementIndices.Num() > RefinementTiers.Num())
	{
		InOutSaveData.SelectedRefinementIndices.SetNum(RefinementTiers.Num());
	}

	for (int32 TierIndex = 0; TierIndex < RefinementTiers.Num(); ++TierIndex)
	{
		int32& Selection = InOutSaveData.SelectedRefinementIndices[TierIndex];
		if (!IsRefinementSelectionAllowed(
			InOutSaveData.SkillLevel,
			TierIndex,
			Selection))
		{
			Selection = INDEX_NONE;
		}
	}
}

UTexture2D* URPGSkillDefinition::GetBaseIcon() const
{
	const FRPGSkillDataTable* Row = SkillDataHandle.IsNull() ? nullptr
		: SkillDataHandle.GetRow<FRPGSkillDataTable>(TEXT("GetBaseIcon"));
	return ResolveBaseSkillIcon(SkillIcon, Row);
}

UTexture2D* URPGSkillDefinition::GetIconForContext(AActor* InActor) const
{
	if (InActor && InActor->GetNetMode() == NM_DedicatedServer) return nullptr;
	const auto* Mode = FindActiveSkillMode(InActor, ModeOverrides);
	return Mode && Mode->NewIcon ? Mode->NewIcon : GetBaseIcon();
}

void URPGSkillDefinition::BuildRuntimeSpec(
	AActor* InActor,
	const FRPGSkillSaveData& SaveData,
	FRPGSkillRuntimeSpec& OutSpec) const
{
	FRPGSkillSaveData NormalizedSaveData = SaveData;
	NormalizeSaveData(NormalizedSaveData);

	OutSpec.Reset();
	OutSpec.SkillTag = SkillTag;
	OutSpec.bGreatSwordRageSkill = bGreatSwordRageSkill;
	OutSpec.GreatSwordRageCost = GreatSwordRageCost;
	OutSpec.GreatSwordRageDamageMultiplier = GreatSwordRageDamageMultiplier;
	// Montage timing and notifies remain authoritative. UI and Niagara are local presentation.
	const bool bPresent = !InActor || InActor->GetNetMode() != NM_DedicatedServer;
	if (bPresent)
	{
		OutSpec.DisplayName = SkillName;
		OutSpec.Icon = SkillIcon;
		OutSpec.VFX = SkillVFX.Get();
	}
	OutSpec.SkillLevel = NormalizedSaveData.SkillLevel;
	OutSpec.Montage = SkillMontage;
	OutSpec.ActionClass = DefaultActionClass;
	OutSpec.ExecutionPolicyClass = DefaultExecutionPolicyClass;
	OutSpec.ExecutionConfig = DefaultExecutionConfig;
	OutSpec.TargetingPolicyClass = DefaultTargetingPolicyClass;
	OutSpec.TargetingConfig = DefaultTargetingConfig;
	OutSpec.BaseCooldown = BaseCooldown;
	OutSpec.Contributions = Contributions;
	OutSpec.ContributionHitSection = ContributionHitSection;
	OutSpec.TargetingProfile = TargetingProfile;
	OutSpec.SecurityProfile = SecurityProfile;
	OutSpec.HitReactionPolicy = HitReactionPolicy;
	OutSpec.StunDuration = StunDuration;
	OutSpec.Knockback = Knockback;
	OutSpec.Slow = Slow;
	OutSpec.Burn = Burn;
	OutSpec.DefenseReduction = DefenseReduction;
	OutSpec.DamageTakenIncrease = DamageTakenIncrease;
	OutSpec.AdditionalDebuffs = AdditionalDebuffs;
	OutSpec.Stagger = Stagger;
	OutSpec.ActivationImmunities = ActivationImmunities;
	ApplyDefinitionExecutionDefaults(OutSpec);

	if (!SkillDataHandle.IsNull())
	{
		if (const FRPGSkillDataTable* Row =
			SkillDataHandle.GetRow<FRPGSkillDataTable>(TEXT("BuildRuntimeSpec")))
		{
			// A missing or invalid table damage value remains fail-closed at application.
			OutSpec.BaseDamage = Row->AttackPower;
			if (bPresent)
			{
				OutSpec.Icon = ResolveBaseSkillIcon(SkillIcon, Row);
				if (OutSpec.DisplayName.IsEmpty() && !Row->SkillName.IsNone())
					OutSpec.DisplayName = FText::FromName(Row->SkillName);
			}
		}
	}

	const int32 SelectionCount = FMath::Max(3, RefinementTiers.Num());
	OutSpec.SelectedRefinementIndices.Init(INDEX_NONE, SelectionCount);
	for (int32 TierIndex = 0; TierIndex < RefinementTiers.Num(); ++TierIndex)
	{
		if (!NormalizedSaveData.SelectedRefinementIndices.IsValidIndex(TierIndex))
		{
			continue;
		}

		const FRPGSkillRefinementTier& Tier = RefinementTiers[TierIndex];
		const int32 OptionIndex =
			NormalizedSaveData.SelectedRefinementIndices[TierIndex];
		if (!Tier.Options.IsValidIndex(OptionIndex))
		{
			continue;
		}

		OutSpec.SelectedRefinementIndices[TierIndex] = OptionIndex;
		const FRPGSkillRefinementOption& Option = Tier.Options[OptionIndex];
		const float Reduction = Option.CooldownReductionSeconds;
		const float CombinedReduction = OutSpec.CooldownReductionSeconds + Reduction;
		if (FMath::IsFinite(Reduction) && Reduction >= 0.0f && FMath::IsFinite(CombinedReduction))
			OutSpec.CooldownReductionSeconds = CombinedReduction;
		if (Option.RefinementTag.IsValid())
		{
			OutSpec.RefinementTags.AddTag(Option.RefinementTag);
		}

		for (const FRPGSkillModifier& Modifier : Option.StatModifiers)
		{
			if (!Modifier.StatTag.IsValid() ||
				!FMath::IsFinite(Modifier.ScalarValue))
			{
				continue;
			}

			float& ComposedScalar = OutSpec.StatScalars.FindOrAdd(Modifier.StatTag, 1.0f);
			const float CandidateScalar =
				ComposedScalar * Modifier.ScalarValue;
			if (FMath::IsFinite(CandidateScalar))
			{
				ComposedScalar = CandidateScalar;
			}
		}

		if (Option.OverrideActionClass)
		{
			OutSpec.ActionClass = Option.OverrideActionClass;
		}
		if (Option.OverrideExecutionPolicyClass)
		{
			OutSpec.ExecutionPolicyClass = Option.OverrideExecutionPolicyClass;
			OutSpec.ExecutionConfig = Option.OverrideExecutionConfig;
		}
		else if (Option.OverrideExecutionConfig.IsValid())
		{
			OutSpec.ExecutionConfig = Option.OverrideExecutionConfig;
		}
		if (Option.OverrideTargetingPolicyClass)
		{
			OutSpec.TargetingPolicyClass = Option.OverrideTargetingPolicyClass;
			OutSpec.TargetingConfig = Option.OverrideTargetingConfig;
		}
		else if (Option.OverrideTargetingConfig.IsValid())
		{
			OutSpec.TargetingConfig = Option.OverrideTargetingConfig;
		}
		if (Option.OverrideMontage)
		{
			OutSpec.Montage = Option.OverrideMontage;
		}
		if (bPresent && !Option.OverrideVFX.IsNull())
		{
			OutSpec.VFX = Option.OverrideVFX.Get();
		}
	}

	// State overrides are intentionally resolved after refinements. This provides a
	// deterministic final layer for identities, stances, and transformation modes.
	if (const auto* Mode = FindActiveSkillMode(InActor, ModeOverrides))
	{
		const auto& Override = *Mode;
		if (bPresent && Override.NewIcon)
		{
			OutSpec.Icon = Override.NewIcon;
		}
		if (Override.NewMontage)
		{
			OutSpec.Montage = Override.NewMontage;
		}
		if (Override.NewActionClass)
		{
			OutSpec.ActionClass = Override.NewActionClass;
		}
		if (Override.NewExecutionPolicyClass)
		{
			OutSpec.ExecutionPolicyClass = Override.NewExecutionPolicyClass;
			OutSpec.ExecutionConfig = Override.NewExecutionConfig;
		}
		else if (Override.NewExecutionConfig.IsValid())
		{
			OutSpec.ExecutionConfig = Override.NewExecutionConfig;
		}
		if (Override.NewTargetingPolicyClass)
		{
			OutSpec.TargetingPolicyClass = Override.NewTargetingPolicyClass;
			OutSpec.TargetingConfig = Override.NewTargetingConfig;
		}
		else if (Override.NewTargetingConfig.IsValid())
		{
			OutSpec.TargetingConfig = Override.NewTargetingConfig;
		}
		if (FMath::IsFinite(Override.DamageMultiplier) &&
			!FMath::IsNearlyEqual(Override.DamageMultiplier, 1.0f))
		{
			static const FGameplayTag DamageStatTag =
				FGameplayTag::RequestGameplayTag(TEXT("Shared.Stat.Damage"), false);
			if (DamageStatTag.IsValid())
			{
				float& DamageScalar = OutSpec.StatScalars.FindOrAdd(DamageStatTag, 1.0f);
				const float CandidateDamageScalar =
					DamageScalar * Override.DamageMultiplier;
				if (FMath::IsFinite(CandidateDamageScalar))
				{
					DamageScalar = CandidateDamageScalar;
				}
			}
		}
	}
}

void URPGSkillDefinition::GetSkillDataForContext(
	AActor* InActor,
	const TArray<int32>& SelectedRefinements,
	UTexture2D*& OutIcon,
	UAnimMontage*& OutMontage,
	TSubclassOf<URPGSkillAction>& OutActionClass) const
{
	FRPGSkillSaveData SaveData;
	SaveData.SkillLevel = FMath::Max(1, MaxSkillLevel);
	SaveData.SelectedRefinementIndices = SelectedRefinements;

	FRPGSkillRuntimeSpec RuntimeSpec;
	BuildRuntimeSpec(InActor, SaveData, RuntimeSpec);
	OutIcon = RuntimeSpec.Icon;
	OutMontage = RuntimeSpec.Montage;
	OutActionClass = RuntimeSpec.ActionClass;
}

void URPGSkillDefinition::ApplyDefinitionExecutionDefaults(
	FRPGSkillRuntimeSpec& OutSpec) const
{
}
