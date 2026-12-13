#if WITH_DEV_AUTOMATION_TESTS
#include "Town/RPGTownCharacterComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGTownSeatTest, "ProjectRPG.Online.TownCharacterSeat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGTownSeatTest::RunTest(const FString&)
{
	const FString Character = TEXT("301fd625-b072-4a16-8736-5ade849dd213");
	const FString Body = FString::Printf(TEXT(R"json({
		"steamId":"76561198000000123","name":"Explorer","characterId":"%s",
		"progression":{"characterId":"%s","classId":"RPGPlayerClassDefinition:GreatSwordWarrior",
		"profileId":"FirstSlice.GreatSword.v1","revision":"3","experience":100,"level":2,
		"totalSP":3,"usedSP":0,"milestones":1,"identityUnlocked":false,
		"skills":[],"skillSlots":["","","","","","","",""]}
	})json"), *Character, *Character);
	const FString Owner = TEXT("76561198000000123");
	FString Name, Steam;
	FRPGCharacterProgressionSnapshot Record;
	const auto Decode = [&](const FString& Input, const FString& Platform)
	{
		return URPGTownCharacterComponent::Decode(Input, Platform, true, Name, Steam, Record);
	};
	TestTrue(TEXT("Owned seat"), Decode(Body, Owner));
	TestTrue(TEXT("Server context"), Name == TEXT("Explorer") && Steam == Owner && Record.CharacterId == Character
		&& Record.Revision == 3 && Record.TotalSP == 3 && Record.SkillSlots.Num() == 8);
	TestFalse(TEXT("Different platform account"), Decode(Body, TEXT("76561198000000456")));
	FString Swapped = Body;
	Swapped[Swapped.Find(Character)] = TEXT('4');
	TestFalse(TEXT("Foreign record"), Decode(Swapped, Owner));
	TestFalse(TEXT("Unversioned name alone cannot supply growth"), Decode(Owner + TEXT("\nExplorer"), Owner));
	TestFalse(TEXT("Invalid persisted revision"), Decode(Body.Replace(TEXT("\"3\""), TEXT("\"0\"")), Owner));
	return true;
}
#endif
