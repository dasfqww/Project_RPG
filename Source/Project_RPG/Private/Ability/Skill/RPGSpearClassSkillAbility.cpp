#include "Ability/Skill/RPGSpearClassSkillAbility.h"

#include "Ability/Player/RPGSpearCombat.h"
#include "Ability/Player/RPGSpearTechniques.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Combat/HitQuery/RPGHitQueryTypes.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/RPGSpearShieldWeapon.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGGameplayTags.h"
#include "Skill/RPGSkillDefinition.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearClassSkillAbility)

namespace
{
	enum class ESpearAction : uint8 { Advance, Counter, Flurry, Barrier };

	struct FSpearTechnique
	{
		ESpearAction Action;
		FName MontageName;
		int32 Strikes;
		int32 Targets;
	};

	const FSpearTechnique* FindSpearTechnique(FGameplayTag Skill)
	{
		static const TMap<FGameplayTag, FSpearTechnique> Techniques = {
			{ FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Advance")),
				{ ESpearAction::Advance, TEXT("AM_SpearShieldAdvance"), 1, 1 } },
			{ FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Counter")),
				{ ESpearAction::Counter, TEXT("AM_SpearShieldCounter"), 1, 1 } },
			{ FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Flurry")),
				{ ESpearAction::Flurry, TEXT("AM_SpearShieldFlurry"), 2, 4 } },
			{ FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Barrier")),
				{ ESpearAction::Barrier, TEXT("AM_SpearShieldBarrier"), 0, 0 } }
		};
		return Techniques.Find(Skill);
	}
}

URPGSpearClassSkillAbility::URPGSpearClassSkillAbility()
{
	// Keep the class skill tag for silence and the attack tag for weapon draw.
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack")));
	SetAssetTags(Tags);
}

bool URPGSpearClassSkillAbility::CanStartClassSkill(const FGameplayAbilityActorInfo& Info,
	ARPGPlayerWeapon& Weapon, UAnimMontage& Montage) const
{
	const auto* Avatar = Info.AvatarActor.Get();
	const auto* Growth = Avatar ? Avatar->FindComponentByClass<URPGPlayerSkillComponent>() : nullptr;
	const auto* Definition = Growth ? Growth->GetPlayerClassDefinition() : nullptr;
	const auto* Technique = SkillDefinition ? FindSpearTechnique(SkillDefinition->SkillTag) : nullptr;
	if (!Definition || Definition->ClassId != TEXT("SpearShieldKnight")
		|| !Weapon.IsA<ARPGSpearShieldWeapon>() || Weapon.GetWeaponType() != ERPGGladiatorWeaponType::SpearShield
		|| !Technique || Montage.GetFName() != Technique->MontageName || Montage.SlotAnimTracks.Num() != 1) return false;
	if (Technique->Action == ESpearAction::Advance)
	{
		if (!RPGSpearCombat::CanAdvance(Info, Montage)) return false;
	}
	else if (Montage.HasRootMotion() || Montage.SlotAnimTracks[0].SlotName != TEXT("UpperBodySlot")) return false;
	if (Technique->Action == ESpearAction::Barrier
		&& Montage.GetPlayLength() + KINDA_SMALL_NUMBER < URPGSpearBarrierAbility::DurationSeconds) return false;

	int32 Markers = 0;
	for (const auto& Event : Montage.Notifies)
	{
		const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
		if (!Notify || Notify->GetNotifyName_Implementation() != TEXT("SpearShieldThrustHit")) continue;
		const float Time = Event.GetTriggerTime();
		if (!FMath::IsFinite(Time) || Time <= 0.f || Time >= Montage.GetPlayLength()) return false;
		++Markers;
	}
	return Markers == Technique->Strikes;
}

bool URPGSpearClassSkillAbility::IsBarrier() const
{
	const auto* Technique = FindSpearTechnique(GetCastSkillTag());
	return Technique && Technique->Action == ESpearAction::Barrier;
}

void URPGSpearClassSkillAbility::OnClassMontageStarted()
{
	StrikesConsumed = 0;
	bCountered = false;
	if (!IsBarrier()) return;
	auto* ASC = GetCurrentActorInfo()->AbilitySystemComponent.Get();
	if (!ASC) return;
	BlockingASC = ASC;
	ASC->AddLooseGameplayTag(RPGGameplayTags::Player_Status_Blocking);
}

void URPGSpearClassSkillAbility::OnClassMontageEnding()
{
	auto* ASC = BlockingASC.Get();
	BlockingASC.Reset();
	if (ASC) ASC->RemoveLooseGameplayTag(RPGGameplayTags::Player_Status_Blocking);
}

void URPGSpearClassSkillAbility::OnClassMontageNotify(FName NotifyName)
{
	if (NotifyName != TEXT("SpearShieldThrustHit") || !IsClassCastCurrent()) return;
	auto* Pawn = GetClassCaster();
	auto* Spear = Cast<ARPGSpearShieldWeapon>(GetCastWeapon());
	const auto* Technique = FindSpearTechnique(GetCastSkillTag());
	if (!Pawn || !Spear || !Technique || StrikesConsumed >= Technique->Strikes) return;

	// Reserve the marker even on a miss. A second flurry sweep is the only permitted repeat.
	const auto& Profile = ActiveSkillSpec.SecurityProfile;
	if (!Profile.IsValid()) return;
	const int32 PerSweep = FMath::Min(Technique->Targets, Profile.MaximumTargetsPerQuery);
	const int32 Limit = FMath::Min(PerSweep, Profile.MaximumHitsPerActivation - StrikesConsumed * PerSweep);
	++StrikesConsumed;
	const uint64 Serial = GetSkillActivationSerial();
	TArray<FRPGHitQueryResult> Hits;
	if (!RPGSpearCombat::QueryStrike(*Pawn, *Spear, Limit, Hits)) return;
	const float Damage = ActiveSkillSpec.BaseDamage * (bCountered ? 2.f : 1.f);
	bool bConfirmed = false;
	for (const auto& Hit : Hits)
	{
		if (Serial != GetSkillActivationSerial() || !IsClassCastCurrent()) return;
		if (ApplyClassStrike(Hit.HitResult, Damage)) bConfirmed = true;
	}
	if (bConfirmed && Serial == GetSkillActivationSerial() && IsClassCastCurrent())
		RPGSpearCombat::RecoverStamina(*GetCurrentActorInfo()->AbilitySystemComponent.Get());
}

bool URPGSpearClassSkillAbility::TryInterceptWeaponHit(APawn& Attacker, APawn& Defender)
{
	return TryInterceptImpact(Attacker, Defender, Attacker);
}

bool URPGSpearClassSkillAbility::TryInterceptImpact(APawn& Attacker, APawn& Defender, const AActor& Threat)
{
	if (&Defender != GetClassCaster() || !IsClassCastCurrent()) return false;
	const auto* Technique = FindSpearTechnique(GetCastSkillTag());
	if (!Technique || (Technique->Action != ESpearAction::Counter && Technique->Action != ESpearAction::Barrier)) return false;
	auto* ASC = GetCurrentActorInfo()->AbilitySystemComponent.Get();
	return RPGSpearCombat::TryIntercept(Attacker, Defender, Threat, *ASC, [this, Technique]()
	{
		const float Position = GetClassMontagePosition();
		return Technique->Action == ESpearAction::Counter
			? RPGSpearCombat::TryCounter(bCountered, Position)
			: RPGSpearCombat::IsBarrierWindow(Position);
	});
}
