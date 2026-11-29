#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Component/RPGInventoryProjectionComponent.h"
#include "Component/RPGItemCommandComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/Inventory/Projection/RPGInventoryProjectionItemSlotWidget.h"
#include "UI/Inventory/Projection/RPGItemIdDragDropOperation.h"
#include "UI/MVVM/RPGInventoryProjectionViewModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGEquipmentSlotDropTest,
	"ProjectRPG.Item.Interaction.DropBagEquipmentOnSelectedSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGEquipmentSlotDropTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Controller"), Controller)) return false;
	auto* Projection = NewObject<URPGInventoryProjectionComponent>(Controller);
	auto* Commands = NewObject<URPGItemCommandComponent>(Controller);
	Controller->AddInstanceComponent(Projection);
	Controller->AddInstanceComponent(Commands);
	Projection->RegisterComponent();
	Commands->RegisterComponent();
	auto* Model = NewObject<URPGInventoryProjectionViewModel>(Controller);
	Model->InitializeFromPlayerController(Controller);
	ON_SCOPE_EXIT { Model->InitializeFromPlayerController(nullptr); };

	const FRPGItemOwnerRef Owner{ERPGItemOwnerType::Character, TEXT("11111111-2222-3333-4444-555555555555")};
	const FPrimaryAssetId Definition(TEXT("RPGItemDefinition"), TEXT("GameItem.Equipment.Progression.Starter.GreatSword"));
	FRPGItemInstanceState State;
	FRPGItemInstanceState::TryRestore(FGuid::NewGuid(), 1, 1, {}, {}, State);
	FRPGItemRecord Sword;
	FRPGItemRecord::TryRestore(Definition, 1, Owner, {ERPGItemContainerType::Inventory, Owner.OwnerId, 0},
		State, 9007199254740993LL, ERPGItemLifecycleState::Active, {}, Sword);
	if (!TestTrue(TEXT("Ready bag snapshot"), Projection->ApplyAuthoritativeRecords(Owner, {Sword}) &&
		Projection->ApplyCompletedRewardSnapshot(Owner, {Sword}, Projection->GetAuthoritativeSnapshotGeneration()))) return false;

	auto* Source = NewObject<URPGInventoryProjectionItemSlotWidget>(Controller);
	auto* Target = NewObject<URPGInventoryProjectionItemSlotWidget>(Controller);
	Source->SetItem(Sword.GetItemId(), FText::GetEmpty(), Model, false, 0);
	const FGeometry Geometry;
	const FPointerEvent Pointer;
	const FDragDropEvent Event(Pointer, nullptr);
	UDragDropOperation* Operation = nullptr;
	Source->NativeOnDragDetected(Geometry, Pointer, Operation);
	auto* Drag = Cast<URPGItemIdDragDropOperation>(Operation);
	if (!TestNotNull(TEXT("Bag drag"), Drag)) return false;

	Target->SetItem({}, FText::GetEmpty(), Model, true, static_cast<int32>(EEquipmentSlotType::Head));
	TestFalse(TEXT("Sword cannot enter head slot"), Target->NativeOnDrop(Geometry, Event, Drag));
	Target->SetItem({}, FText::GetEmpty(), Model, true, static_cast<int32>(EEquipmentSlotType::Weapon_Primary_R));
	TestTrue(TEXT("Compatible empty weapon slot accepts hover"), Target->NativeOnDragOver(Geometry, Event, Drag));
	Drag->bSplitStack = true;
	TestFalse(TEXT("Split intent cannot equip"), Target->NativeOnDrop(Geometry, Event, Drag));
	Drag->bSplitStack = false;
	Drag->SourceViewModel.Reset();
	TestFalse(TEXT("Drag must belong to the same owner view"), Target->NativeOnDrop(Geometry, Event, Drag));
	Drag->SourceViewModel = Model;
	--Drag->ExpectedRevision;
	TestFalse(TEXT("Drop rechecks revision after hover"), Target->NativeOnDrop(Geometry, Event, Drag));
	++Drag->ExpectedRevision;
	TestFalse(TEXT("Rejected drops submit no command"), Model->bHasLastCommandResult);
	Drag->bSplitStack = true;
	TestFalse(TEXT("Split intent cannot equip"), Target->NativeOnDrop(Geometry, Event, Drag));
	Drag->bSplitStack = false;
	Drag->SourceViewModel.Reset();
	TestFalse(TEXT("Drop requires the same owner model"), Target->NativeOnDrop(Geometry, Event, Drag));
	Drag->SourceViewModel = Model;
	TestFalse(TEXT("Rejected drops sent no command"), Model->bHasLastCommandResult);
	TestTrue(TEXT("Drop submits equip"), Target->NativeOnDrop(Geometry, Event, Drag));
	TestEqual(TEXT("Equipment command"), Model->LastCommandResult.Operation, FName(TEXT("Item.Equip")));
	TestEqual(TEXT("Bag still shows the sword until authoritative refresh"), Model->InventoryItems.Num(), 1);
	TestTrue(TEXT("No provisional weapon appears"), Model->EquipmentItems.IsEmpty());
	return true;
}

#endif
