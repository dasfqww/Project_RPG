#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Ability/RPGNPCGameplayAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Skill/RPGGameplayAbility_SkillContainer.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Poison, "Shared.Status.Damage.Poisoned");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Bleed, "Shared.Status.Damage.Bleeding");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Silence, "Shared.Status.Control.Silenced");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Root, "Shared.Status.Movement.Rooted");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(PoisonImmune, "Shared.Immunity.Status.Poison");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BleedImmune, "Shared.Immunity.Status.Bleed");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(SilenceImmune, "Shared.Immunity.Control.Silence");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RootImmune, "Shared.Immunity.Movement.Root");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(PoisonDamage, "Ability.Data.Status.PoisonDamage");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(PoisonInterval, "Ability.Data.Status.PoisonInterval");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(PoisonSeconds, "Ability.Data.Status.PoisonSeconds");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BleedDamage, "Ability.Data.Status.BleedDamage");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BleedInterval, "Ability.Data.Status.BleedInterval");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BleedSeconds, "Ability.Data.Status.BleedSeconds");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(SilenceSeconds, "Ability.Data.Control.SilenceSeconds");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RootSeconds, "Ability.Data.Control.RootSeconds");
	bool HasStatus(const AActor* Actor, FGameplayTag Tag)
	{
		const auto* ASC = IsValid(Actor) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Actor)) : nullptr;
		return ASC && ASC->GetAvatarActor() == Actor && ASC->HasMatchingGameplayTag(Tag);
	}
	void WritePeriodic(FGameplayAbilitySpec& Spec, const FRPGBurnSettings& Value, FGameplayTag Damage, FGameplayTag Interval, FGameplayTag Duration)
	{
		Spec.SetByCallerTagMagnitudes.Add(Damage, float(Value.TickDamage));
		Spec.SetByCallerTagMagnitudes.Add(Interval, Value.Interval);
		Spec.SetByCallerTagMagnitudes.Add(Duration, Value.Duration);
	}
	FRPGBurnSettings ReadPeriodic(const FGameplayAbilitySpec& Spec, FGameplayTag Damage, FGameplayTag Interval, FGameplayTag Duration)
	{
		FRPGBurnSettings Value;
		const float Raw = Spec.SetByCallerTagMagnitudes.FindRef(Damage);
		if (!FMath::IsFinite(Raw) || Raw < 1.f || Raw > 10000.f || FMath::FloorToFloat(Raw) != Raw) return Value;
		Value.TickDamage = int32(Raw);
		Value.Interval = Spec.SetByCallerTagMagnitudes.FindRef(Interval);
		Value.Duration = Spec.SetByCallerTagMagnitudes.FindRef(Duration);
		return Value.IsValid() ? Value : FRPGBurnSettings();
	}
}

bool FRPGAdditionalDebuffSettings::IsValid() const
{
	return Poison.IsValid() && Bleed.IsValid() && RPGCombatControl::IsValidStunDuration(SilenceSeconds)
		&& RPGCombatControl::IsValidStunDuration(RootSeconds);
}

const FRPGBurnSettings* FRPGAdditionalDebuffSettings::Periodic(ERPGCombatEffectKind Kind) const
{
	if (Kind == ERPGCombatEffectKind::Poison) return &Poison;
	if (Kind == ERPGCombatEffectKind::Bleed) return &Bleed;
	return nullptr;
}

float FRPGAdditionalDebuffSettings::Duration(ERPGCombatEffectKind Kind) const
{
	if (const auto* Value = Periodic(Kind)) return Value->IsEnabled() ? Value->Duration : 0.f;
	if (Kind == ERPGCombatEffectKind::Silence) return SilenceSeconds;
	if (Kind == ERPGCombatEffectKind::Root) return RootSeconds;
	return 0.f;
}

FGameplayTag RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind Kind)
{
	switch (Kind)
	{
	case ERPGCombatEffectKind::Poison: return Poison;
	case ERPGCombatEffectKind::Bleed: return Bleed;
	case ERPGCombatEffectKind::Silence: return Silence;
	case ERPGCombatEffectKind::Root: return Root;
	default: return {};
	}
}

FGameplayTag RPGAdditionalDebuff::ImmunityTag(ERPGCombatEffectKind Kind)
{
	switch (Kind)
	{
	case ERPGCombatEffectKind::Poison: return PoisonImmune;
	case ERPGCombatEffectKind::Bleed: return BleedImmune;
	case ERPGCombatEffectKind::Silence: return SilenceImmune;
	case ERPGCombatEffectKind::Root: return RootImmune;
	default: return {};
	}
}

bool RPGAdditionalDebuff::IsRooted(const AActor* Actor) { return HasStatus(Actor, Root); }

bool RPGAdditionalDebuff::BlocksAbility(const AActor* Actor, const UGameplayAbility* Ability, const FGameplayAbilitySpec* Spec)
{
	if (!RPGCombatControl::IsStunAffectedAbility(Ability) || !HasStatus(Actor, Silence)
		|| Ability->GetAssetTags().HasTag(RPGGameplayTags::Shared_Ability_HitReact)) return false;
	if (Ability->IsA<URPGGameplayAbility_SkillContainer>()) return true;
	const auto& Tags = Ability->GetAssetTags();
	if (Tags.HasTag(FGameplayTag::RequestGameplayTag(FName(TEXT("Player.Ability.Skill"))))
		|| Tags.HasTag(RPGGameplayTags::Player_Ability_IdentitySkill)) return true;
	if (Spec && (Spec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_Skill1)
		|| Spec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_Skill2)
		|| Spec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_Skill3)
		|| Spec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_IdentitySkill)
		|| Spec->GetDynamicSpecSourceTags().HasTag(RPGGameplayTags::InputTag_MustBeHeld_Charge)
		|| Spec->GetDynamicSpecSourceTags().HasTag(RPGGameplayTags::InputTag_Toggleable_ToggleSkill)
		|| Spec->GetDynamicSpecSourceTags().HasTag(FGameplayTag::RequestGameplayTag(FName(TEXT("InputTag.QuickSkill")))))) return true;
	return Ability->IsA<URPGNPCGameplayAbility>() && (Tags.HasTag(RPGGameplayTags::NPC_Ability_Melee)
		|| Tags.HasTag(RPGGameplayTags::NPC_Ability_Ranged) || Tags.HasTag(RPGGameplayTags::NPC_Ability_SummonNPCs)
		|| Tags.HasTag(RPGGameplayTags::NPC_Ability_Berserk) || Tags.HasTag(RPGGameplayTags::NPC_Ability_MeleeAttack)
		|| Tags.HasTag(RPGGameplayTags::NPC_Ability_BerserkAttack));
}

bool RPGAdditionalDebuff::SetGrantedSettings(FGameplayAbilitySpec& Spec, const FRPGAdditionalDebuffSettings& Settings)
{
	if (!Settings.IsValid()) return false;
	WritePeriodic(Spec, Settings.Poison, PoisonDamage, PoisonInterval, PoisonSeconds);
	WritePeriodic(Spec, Settings.Bleed, BleedDamage, BleedInterval, BleedSeconds);
	Spec.SetByCallerTagMagnitudes.Add(SilenceSeconds, Settings.SilenceSeconds);
	Spec.SetByCallerTagMagnitudes.Add(RootSeconds, Settings.RootSeconds);
	return true;
}

FRPGAdditionalDebuffSettings RPGAdditionalDebuff::GetGrantedSettings(const FGameplayAbilitySpec* Spec)
{
	FRPGAdditionalDebuffSettings Settings;
	if (!Spec) return Settings;
	Settings.Poison = ReadPeriodic(*Spec, PoisonDamage, PoisonInterval, PoisonSeconds);
	Settings.Bleed = ReadPeriodic(*Spec, BleedDamage, BleedInterval, BleedSeconds);
	Settings.SilenceSeconds = Spec->SetByCallerTagMagnitudes.FindRef(SilenceSeconds);
	Settings.RootSeconds = Spec->SetByCallerTagMagnitudes.FindRef(RootSeconds);
	return Settings.IsValid() ? Settings : FRPGAdditionalDebuffSettings();
}
