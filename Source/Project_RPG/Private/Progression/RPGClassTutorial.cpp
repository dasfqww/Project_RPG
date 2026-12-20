#include "Progression/RPGClassTutorial.h"

#include "Ability/Player/RPGBowBasicShotAbility.h"
#include "Ability/Player/RPGFireBoltAbility.h"
#include "Ability/Player/RPGSpearThrustAbility.h"
#include "Ability/RPGComboSkillAbility.h"
#include "Ability/Skill/RPGBowRapidShotAbility.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "GameFramework/Actor.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGGameplayTags.h"

#define LOCTEXT_NAMESPACE "RPGClassTutorial"

const FRPGClassTutorial* FRPGClassTutorial::Find(FName ClassId)
{
	static const TMap<FName, FRPGClassTutorial> Profiles = {
		{ TEXT("GreatSwordWarrior"), {
			RPGGameplayTags::Player_Ability_Attack_Light_GreatSword, URPGComboSkillAbility::StaticClass(),
			RPGGameplayTags::Player_Ability_Skill_AssultBlade, RPGGameplayTags::Player_Ability_Skill_Charge,
			RPGGameplayTags::Player_Ability_Skill_WhirlWind, true,
			LOCTEXT("Assault", "돌진 베기"), LOCTEXT("Charge", "차지 공격 · 끝까지 모아 사용"),
			LOCTEXT("Whirlwind", "회전 베기"),
			LOCTEXT("Advance", "가림막 옆으로 이동하세요. 02 접근 표시 밖에서 [{0}] 돌진 베기를 시작하고, 표시 안에서 마쳐 주세요."), FText::GetEmpty() } },
		{ TEXT("BowArcher"), {
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack.Light.Bow")), URPGBowBasicShotAbility::StaticClass(),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Bow.RetreatShot")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Bow.RapidShot")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Bow.PiercingShot")), false,
			LOCTEXT("Retreat", "후퇴 사격"), LOCTEXT("Rapid", "연속 사격 · 세 발 모두 발사"),
			LOCTEXT("Pierce", "관통 사격"),
			LOCTEXT("Backstep", "02 접근 표시 밖에서 표시를 등지고 [{0}] 후퇴 사격을 사용해 표시 안에 착지하세요."),
			LOCTEXT("PracticePiercing", "관통 사격을 편성·저장한 뒤 표적에 적중해 무력화를 누적하세요.") } },
		{ TEXT("SpearShieldKnight"), {
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack.Light.SpearShield")), URPGSpearThrustAbility::StaticClass(),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Advance")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Counter")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.SpearShield.Flurry")), false,
			LOCTEXT("SpearAdvance", "진격 찌르기"), LOCTEXT("SpearCounter", "받아치기"),
			LOCTEXT("SpearFlurry", "관통 연격"),
			LOCTEXT("SpearApproach", "02 접근 표시 밖에서 표시를 향해 [{0}] 진격 찌르기를 사용하세요. 1m 이상 이동해 표시 안에서 마쳐 주세요."),
			LOCTEXT("PracticeFlurry", "관통 연격을 편성·저장한 뒤 표적에 적중해 무력화를 누적하세요.") } },
		{ TEXT("PilgrimCleric"), {
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack.Light.FireBolt")), URPGFireBoltAbility::StaticClass(),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.PilgrimCleric.Mercy")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.PilgrimCleric.GuardianBell")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.PilgrimCleric.Judgment")), false,
			LOCTEXT("PilgrimMercy", "자비의 빛"), LOCTEXT("PilgrimGuardianBell", "수호의 종"),
			LOCTEXT("PilgrimJudgment", "심판의 광선"),
			LOCTEXT("CastMercy", "02 접근 표시 안에서 [{0}] 자비의 빛을 시작하고 끝까지 시전하세요."),
			LOCTEXT("PracticeJudgment", "심판의 광선을 편성·저장한 뒤 표적에 적중해 무력화를 누적하세요."), true } },
		{ TEXT("Elementalist"), {
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack.Light.FireBolt")), URPGFireBoltAbility::StaticClass(),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.FrostWave")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.FireZone")),
			FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.IceSpear")), false,
			LOCTEXT("FrostWave", "서리 파동"), LOCTEXT("FireZone", "화염 지대"),
			LOCTEXT("IceSpear", "얼음창"),
			LOCTEXT("CastFrostWave", "02 접근 표시 안에서 [{0}] 서리 파동을 시작하고 끝까지 시전하세요."),
			LOCTEXT("PracticeIceSpear", "얼음창을 편성·저장한 뒤 표적에 적중해 무력화를 누적하세요."), true } }
	};
	return Profiles.Find(ClassId);
}

const FRPGClassTutorial* FRPGClassTutorial::ForActor(const AActor* Actor)
{
	const auto* Skills = Actor ? Actor->FindComponentByClass<URPGPlayerSkillComponent>() : nullptr;
	const auto* Class = Skills ? Skills->GetPlayerClassDefinition() : nullptr;
	return Class ? Find(Class->ClassId) : nullptr;
}

const FRPGClassTutorial* FRPGClassTutorial::ForGuide(const AActor* Actor)
{
	// Legacy guide-only pawns have no skill component. Never substitute another class during restoration.
	return Actor && !Actor->FindComponentByClass<URPGPlayerSkillComponent>()
		? Find(TEXT("GreatSwordWarrior")) : ForActor(Actor);
}

bool FRPGClassTutorial::MatchesBasicAttack(const UGameplayAbility& Ability) const
{
	return Ability.IsA(BasicAbility) && Ability.GetAssetTags().HasTagExact(BasicAttack);
}

bool FRPGClassTutorial::FinishedRequiredShots(const UGameplayAbility& Ability) const
{
	if (const auto* Shot = Cast<URPGBowBasicShotAbility>(&Ability)) return Shot->DidFire();
	if (const auto* Volley = Cast<URPGBowRapidShotAbility>(&Ability)) return Volley->DidFireAllShots();
	return true;
}

#undef LOCTEXT_NAMESPACE
