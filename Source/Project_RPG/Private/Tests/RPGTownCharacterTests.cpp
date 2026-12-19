#if WITH_DEV_AUTOMATION_TESTS
#include "Town/RPGTownCharacterComponent.h"
#include "Component/RPGInventoryProjectionComponent.h"
#include "Component/RPGItemCommandComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Item/Policy/RPGItemActionPolicy.h"
#include "Misc/AutomationTest.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UI/MVVM/RPGInventoryProjectionViewModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGTownSeatTest, "ProjectRPG.Online.TownCharacterSeat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGTownSeatTest::RunTest(const FString&)
{
	const FString Character = TEXT("301fd625-b072-4a16-8736-5ade849dd213");
	const FString Legacy = FString::Printf(TEXT(R"json({
		"steamId":"76561198000000123","name":"Explorer","characterId":"%s",
		"progression":{"characterId":"%s","classId":"RPGPlayerClassDefinition:GreatSwordWarrior",
		"profileId":"FirstSlice.GreatSword.v1","revision":"3","experience":100,"level":2,
		"totalSP":3,"usedSP":0,"milestones":1,"identityUnlocked":false,
		"skills":[],"skillSlots":["","","","","","","",""]}
	})json"), *Character, *Character);
	const FString Gear = FString::Printf(TEXT(R"json({
		"definitionType":"RPGItemDefinition","definitionName":"GameItem.Equipment.Progression.Starter.GreatSword","definitionVersion":1,
		"owner":{"type":"Character","ownerId":"%s"},
		"location":{"containerType":"Equipment","containerId":"%s","slotIndex":9},
		"state":{"instanceId":"407d4a33-e332-4915-a707-0acec850ea11","generationSeed":0,"quantity":1,"instanceTags":[],"statValues":[],
			"equipmentProgression":{"growthBandId":"FirstSlice","ruleVersion":1,"level":2}},
		"revision":9007199254740993,"lifecycleState":"Active",
		"metadata":{"bindState":"CharacterBound","durability":{"current":0,"maximum":0},
			"creationSource":"CharacterCreation","expiresAtUtc":null,"isLocked":false}
	})json"), *Character, *Character);
	const auto WithItems = [&Legacy](const FString& Items)
	{
		return Legacy.LeftChop(1) + TEXT(R"json(,"items":{"items":[)json") + Items + TEXT("]}}");
	};
	const FString Body = WithItems(Gear);
	const FString Owner = TEXT("76561198000000123");
	FString Name, Steam;
	FRPGCharacterProgressionSnapshot Record;
	TArray<FRPGItemRecord> Items;
	const auto Decode = [&](const FString& Input, const FString& Platform)
	{
		return URPGTownCharacterComponent::Decode(Input, Platform, true, Name, Steam, Record, Items);
	};
	TestTrue(TEXT("Owned seat"), Decode(Body, Owner));
	TestTrue(TEXT("Server context"), Name == TEXT("Explorer") && Steam == Owner && Record.CharacterId == Character
		&& Record.Revision == 3 && Record.TotalSP == 3 && Record.SkillSlots.Num() == 8);
	TestTrue(TEXT("Equipment revision and enhancement survive admission"), Items.Num() == 1
		&& Items[0].GetRevision() == 9007199254740993LL && Items[0].GetState().GetEquipmentProgression().Level == 2);
	const FString Bow = Gear.Replace(TEXT("Progression.Starter.GreatSword"), TEXT("Weapon.Bow"));
	TestTrue(TEXT("Enhanced bow in primary slot"), Decode(WithItems(Bow), Owner));
	TestFalse(TEXT("Enhanced bow in chest slot"), Decode(WithItems(Bow.Replace(TEXT("Index\":9"), TEXT("Index\":1"))), Owner));
	TestFalse(TEXT("Enhanced greatsword in secondary slot"), Decode(WithItems(Gear.Replace(TEXT("Index\":9"), TEXT("Index\":11"))), Owner));
	TestFalse(TEXT("Unknown enhanced weapon version"), Decode(WithItems(Bow.Replace(TEXT("definitionVersion\":1"), TEXT("definitionVersion\":2"))), Owner));
	const FString OldGear = Gear.Replace(TEXT(R"json({"growthBandId":"FirstSlice","ruleVersion":1,"level":2})json"), TEXT("null"));
	TestTrue(TEXT("Legacy gear keeps unset growth"), Decode(WithItems(OldGear), Owner)
		&& Items.Num() == 1 && !Items[0].GetState().GetEquipmentProgression().IsSet());
	TestFalse(TEXT("Missing item snapshot"), Decode(Legacy, Owner));
	TestTrue(TEXT("An explicitly empty inventory is valid"), Decode(WithItems(TEXT("")), Owner) && Items.IsEmpty());
	TestFalse(TEXT("Foreign item owner"), Decode(WithItems(Gear.Replace(*Character, TEXT("c07d4a33-e332-4915-a707-0acec850ea11"))), Owner));
	const FString Other = Gear.Replace(TEXT("407d4a33"), TEXT("507d4a33"));
	const FString Bag = Bow.Replace(TEXT("407d4a33"), TEXT("507d4a33")).Replace(TEXT("level\":2"), TEXT("level\":0"))
		.Replace(TEXT("\"Equipment\""), TEXT("\"Inventory\"")).Replace(TEXT("Index\":9"), TEXT("Index\":239"));
	const FString Mail = Other.Replace(TEXT("\"Equipment\""), TEXT("\"Mail\"")).Replace(TEXT("507d4a33"), TEXT("607d4a33"))
		.Replace(*FString::Printf(TEXT("\"containerId\":\"%s\""), *Character), TEXT("\"containerId\":\"reward-1\""));
	TestTrue(TEXT("Equipment, bag and separate reward attachments can coexist"),
		Decode(WithItems(Gear + TEXT(",") + Bag + TEXT(",") + Mail), Owner) && Items.Num() == 3);
	if (Items.Num() != 3) return false;
	auto* World = UWorld::CreateWorld(EWorldType::Game, false,
		MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()), GetTransientPackage());
	if (!TestNotNull(TEXT("Inventory world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	if (auto* PC = World->SpawnActor<APlayerController>())
	{
		auto* Projection = NewObject<URPGInventoryProjectionComponent>(PC);
		auto* Commands = NewObject<URPGItemCommandComponent>(PC);
		PC->AddInstanceComponent(Projection);
		PC->AddInstanceComponent(Commands);
		Projection->RegisterComponent();
		Commands->RegisterComponent();
		auto* Model = NewObject<URPGInventoryProjectionViewModel>(PC);
		Model->InitializeFromPlayerController(PC);
		TestTrue(TEXT("Apply decoded items"), Projection->ApplyAuthoritativeRecords(Items[0].GetOwner(), Items));
		Projection->SetLoadState(ERPGInventoryProjectionLoadState::Ready);
		TestFalse(TEXT("Normal snapshot permits commands"), Model->GetInventoryCapacity().bItemChangesBlocked);
		FRPGItemActionPolicyRegistry Policies;
		FRPGItemActionPolicy BowPolicy;
		BowPolicy.DefinitionId = Items[1].GetDefinitionId();
		BowPolicy.DefinitionVersion = Items[1].GetDefinitionVersion();
		BowPolicy.CompatibleEquipmentSlots = { EEquipmentSlotType::Weapon_Primary_R, EEquipmentSlotType::Weapon_Secondary_R };
		TestTrue(TEXT("Bow definition supports both sets"), Policies.RegisterPolicy(BowPolicy));
		const FGuid BowId = Items[1].GetItemId();
		TestTrue(TEXT("Starter bow is available in the bag"), Model->GetItemSlotPresentationState(BowId,
			ERPGItemContainerType::Inventory) == ERPGItemSlotPresentationState::Idle);
		FGuid Request;
		TestFalse(TEXT("Growth bow cannot fall back to secondary when primary is occupied"),
			Model->RequestDefaultActionUsingPolicies(BowId, Policies, Request));
		TestFalse(TEXT("Direct secondary equip also checks the growth recipe"),
			Model->RequestEquip(BowId, EEquipmentSlotType::Weapon_Secondary_R, Request));
		TestTrue(TEXT("Invalid equip never reserves a slot"), !Request.IsValid() && Model->PendingItemCommandCount == 0);
		Projection->bReadOnlyRegion = true;
		Projection->OnRep_LoadState();
		TestTrue(TEXT("Read-only inventory remains visible"), Model->EquipmentItems.Num() == 1
			&& Model->InventoryItems.Num() == 1 && Model->MailItems.Num() == 1
			&& Model->GetInventoryCapacity().bItemChangesBlocked && !Model->GetCommandFeedbackText().IsEmpty());
		TestFalse(TEXT("No regional unequip"), Model->RequestUnequip(Items[0].GetItemId(), 0, Request));
		TestFalse(TEXT("No regional move"), Model->RequestMoveItem(Items[1].GetItemId(), Items[1].GetRevision(), 0, Request));
		TestFalse(TEXT("No regional mail claim"), Model->RequestClaimMail(Items[2].GetItemId(), 0, Request));
		TestFalse(TEXT("No regional sort"), Model->CanSortInventoryTab(EItemCategory::Craft));
		TestTrue(TEXT("No pending request"), !Request.IsValid() && Model->PendingItemCommandCount == 0);
		Model->InitializeFromPlayerController(nullptr);
	}
	else AddError(TEXT("Inventory controller unavailable"));
	RPGTestWorld::Destroy(World);
	TestFalse(TEXT("Bag beyond the last tab"), Decode(WithItems(Bag.Replace(TEXT("Index\":239"), TEXT("Index\":240"))), Owner));
	TestFalse(TEXT("Bag for another character"), Decode(WithItems(Bag.Replace(TEXT("containerId\":\"3"), TEXT("containerId\":\"4"))), Owner));
	TestFalse(TEXT("Equipped stacks are rejected"), Decode(WithItems(Gear.Replace(TEXT("quantity\":1"), TEXT("quantity\":2"))), Owner));
	TestFalse(TEXT("Duplicate equipment slot"), Decode(WithItems(Gear + TEXT(",") + Other), Owner));
	TestFalse(TEXT("Duplicate instance across containers"), Decode(WithItems(Gear + TEXT(",") + Bag.Replace(TEXT("507d4a33"), TEXT("407d4a33"))), Owner));
	TestFalse(TEXT("Unknown equipment slot"), Decode(WithItems(Gear.Replace(TEXT("Index\":9"), TEXT("Index\":14"))), Owner));
	TestFalse(TEXT("Equipment container must be this character"), Decode(WithItems(Gear.Replace(TEXT("containerId\":\"3"), TEXT("containerId\":\"4"))), Owner));
	TestFalse(TEXT("Stored items need a committed revision"), Decode(WithItems(Gear.Replace(TEXT("9007199254740993"), TEXT("0"))), Owner));
	TestTrue(TEXT("Rejected seat does not expose partial item records"), Items.IsEmpty());
	TestFalse(TEXT("Different platform account"), Decode(Body, TEXT("76561198000000456")));
	FString Swapped = Body;
	Swapped[Swapped.Find(Character)] = TEXT('4');
	TestFalse(TEXT("Foreign record"), Decode(Swapped, Owner));
	TestFalse(TEXT("Unversioned name alone cannot supply growth"), Decode(Owner + TEXT("\nExplorer"), Owner));
	TestFalse(TEXT("Invalid persisted revision"), Decode(Body.Replace(TEXT("\"3\""), TEXT("\"0\"")), Owner));
	return true;
}
#endif
