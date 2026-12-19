#include "Progression/RPGClassTutorial.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ability/Player/RPGBowBasicShotAbility.h"
#include "Ability/Skill/RPGBowRapidShotAbility.h"
#include "Misc/AutomationTest.h"
#include "RPGGameplayTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGClassTutorialTest, "ProjectRPG.Online.ClassTutorial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGClassTutorialTest::RunTest(const FString&)
{
	const auto* Sword = FRPGClassTutorial::Find(TEXT("GreatSwordWarrior"));
	const auto* Bow = FRPGClassTutorial::Find(TEXT("BowArcher"));
	if (!TestNotNull(TEXT("Sword"), Sword) || !TestNotNull(TEXT("Bow"), Bow)) return false;
	TestNull(TEXT("Unknown classes cannot start objectives"), FRPGClassTutorial::Find(NAME_None));
	TestTrue(TEXT("Charge release still required"), Sword->bRequiresMaximumCharge
		&& Sword->SecondSkill == RPGGameplayTags::Player_Ability_Skill_Charge);
	TestTrue(TEXT("Bow has a distinct spatial task"), !Bow->bRequiresMaximumCharge
		&& Bow->MovementSkill.ToString() == TEXT("Player.Ability.Skill.Bow.RetreatShot")
		&& Bow->AreaPracticeSkill.ToString() == TEXT("Player.Ability.Skill.Bow.PiercingShot"));
	const auto* Basic = GetDefault<URPGBowBasicShotAbility>();
	TestTrue(TEXT("Bow attack matches only its own tutorial"), Bow->MatchesBasicAttack(*Basic) && !Sword->MatchesBasicAttack(*Basic));
	TestFalse(TEXT("An ability grant is not a shot"), Bow->FinishedRequiredShots(*Basic));
	TestFalse(TEXT("An empty volley cannot finish the last task"), Bow->FinishedRequiredShots(*GetDefault<URPGBowRapidShotAbility>()));
	return true;
}
#endif
