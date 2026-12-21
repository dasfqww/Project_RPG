#include "AI/RPGBossPatternDefinition.h"
#include "Ability/RPGBossGameplayAbility.h"
#include "Ability/RPGBossTelegraphedStrikeAbility.h"

bool FRPGBossPatternDefinition::IsConfigured() const
{
	return PatternId.IsValid() || AbilityClass || Settings || TelegraphPolicy != ERPGBossTelegraphPolicy::Inherit ||
		!FollowUpStrikes.IsEmpty() || bCanStartDuringApproach || Weight != 1.f || RepeatDelaySeconds != 0.f;
}

bool FRPGBossPatternDefinition::Validate(FText& OutError) const
{
	const UClass* Class = AbilityClass.Get();
	if (!PatternId.IsValid() || !Class || !Class->IsChildOf(URPGBossGameplayAbility::StaticClass()) ||
		Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists) ||
		static_cast<uint8>(TelegraphPolicy) > static_cast<uint8>(ERPGBossTelegraphPolicy::Hide))
	{
		OutError = FText::FromString(TEXT("A pattern needs a valid ID, concrete boss ability and valid telegraph policy."));
		return false;
	}
	if (!FMath::IsFinite(Weight) || Weight <= 0.f || !FMath::IsFinite(RepeatDelaySeconds) || RepeatDelaySeconds < 0.f)
	{
		OutError = FText::FromString(TEXT("Pattern weight must be positive and spacing must be nonnegative and finite."));
		return false;
	}
	if (!FollowUpStrikes.IsEmpty())
	{
		auto SupportsFrame = [](const UClass* Step)
		{
			if (!Step || Step->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return false;
			const auto* Strike = Cast<URPGBossTelegraphedStrikeAbility>(Step->GetDefaultObject());
			return Strike && Strike->SupportsFixedAttackFrame();
		};
		if (Settings || !SupportsFrame(Class) || FollowUpStrikes.ContainsByPredicate(
			[&](const auto& Step) { return !SupportsFrame(Step.Get()); }))
		{
			OutError = FText::FromString(TEXT("A fixed chain needs boss-origin area strikes without per-mechanic settings."));
			return false;
		}
	}
	return Class->GetDefaultObject<URPGBossGameplayAbility>()->ValidatePatternSettings(Settings, OutError);
}

bool FRPGBossPatternDefinition::ShouldShowTelegraph(bool bDefault) const
{
	return TelegraphPolicy == ERPGBossTelegraphPolicy::Show ||
		(TelegraphPolicy == ERPGBossTelegraphPolicy::Inherit && bDefault);
}
