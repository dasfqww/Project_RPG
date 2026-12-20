#include "Ability/Skill/RPGElementClassSkillAbility.h"

#include "Ability/Player/RPGElementSpellAbility.h"
#include "Ability/Player/RPGFireBoltAbility.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Player/RPGPlayerState.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGSkillDefinition.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGElementClassSkillAbility)

bool URPGElementClassSkillAbility::CanStartClassSkill(const FGameplayAbilityActorInfo& Info,
	ARPGPlayerWeapon& Weapon, UAnimMontage& Montage) const
{
	const auto* Definition = GetSkillDefinition();
	const auto* Spell = Definition ? URPGElementSpellAbility::ForSkill(Definition->SkillTag) : nullptr;
	return Spell && DamageEffectClass && Weapon.GetWeaponType() == ERPGGladiatorWeaponType::Staff
		&& Spell->ResolveLocalMontage() == &Montage;
}

void URPGElementClassSkillAbility::OnClassMontageStarted()
{
	bReleased = false;
	Origin = {};
	auto* Source = GetClassCaster();
	auto* Staff = GetCastWeapon();
	if (!Source || !Source->HasAuthority() || !Staff) return;
	// The learned skill outlives weapon swaps. Pin the exact equipment grant too,
	// so re-equipping the same actor cannot revive pulses from an old fire zone.
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	const auto* Basic = ASC ? ASC->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()) : nullptr;
	if (!Basic || FRPGElementCast::FindStaff(Source, Basic->Handle) != Staff) return;
	Origin = FRPGElementCast(*Source, *Staff, Basic->Handle);
	Origin.ClassGrant = CurrentSpecHandle;
	Origin.ClassActivation = GetSkillActivationSerial();
}

void URPGElementClassSkillAbility::OnClassMontageNotify(FName NotifyName)
{
	if (bReleased || !IsClassCastCurrent()) return;
	const auto* Spell = URPGElementSpellAbility::ForSkill(GetCastSkillTag());
	auto* Source = GetClassCaster();
	if (!Spell || NotifyName != Spell->GetReleaseName() || !Source || !Origin.IsCurrent(Source)
		|| Origin.ClassGrant != CurrentSpecHandle || Origin.Weapon.Get() != GetCastWeapon()) return;
	bReleased = true;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	const auto Spec = MakePlayerDamageEffectSpecHandle(DamageEffectClass, Damage);
	if (!Spec.IsValid() || !IsClassCastCurrent()) return;
	// The common targeting policy already received and validated GAS target data.
	// A candidate pawn is still only a hint for the server's placement and cover traces.
	const FRPGElementCast CastAtRelease = Origin;
	Spell->ReleaseSpell(*Source, CastAtRelease, Cast<APawn>(GetActiveSkillTargetResult().TargetActor.Get()), Spec);
}

void URPGElementClassSkillAbility::OnClassMontageEnding()
{
	bReleased = true;
	Origin = {};
}

URPGElementFusionAbility::URPGElementFusionAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
}

bool URPGElementFusionAbility::AllowsFusion(const APawn& Source, const UAbilitySystemComponent& ASC)
{
	if (!Source.HasAuthority() || IsDungeonGameplayRevoked(&Source)) return false;
	const auto* State = Source.GetPlayerState<ARPGPlayerState>();
	const auto* Skills = Source.FindComponentByClass<URPGPlayerSkillComponent>();
	const auto* Class = Skills ? Skills->GetPlayerClassDefinition() : nullptr;
	// Only the weapon playground can use fusion without an earned staff identity.
	if ((!State || (!State->HasAuthenticatedCharacter() && !State->IsAuthenticatedIdentityRevoked()))
		&& (!Class || !Class->AllowedWeaponTypes.Contains(ERPGGladiatorWeaponType::Staff))) return true;
	const auto* Owner = Source.FindComponentByClass<URPGPlayerClassComponent>();
	const auto* Grant = ASC.FindAbilitySpecFromClass(StaticClass());
	return Class && Class->IdentityAbility == StaticClass() && Skills->IsClassIdentityUnlocked()
		&& Grant && Owner && Owner->CanUseAbilitySpec(Grant->Handle, StaticClass());
}
