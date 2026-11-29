#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Animation/AnimSequence.h"
#include "AssetCompilingManager.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "ContentStreaming.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/WorldSettings.h"
#include "ImageUtils.h"
#include "Item/Definition/RPGItemDefinitionFragments.h"
#include "Item/Equipment/RPGWearableArmor.h"
#include "Manager/DataManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UI/Inventory/Projection/RPGEquipmentPortrait.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGWearableArmorTest, "ProjectRPG.Item.WearableArmor.MannyLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGWearableArmorTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT { Instance->Shutdown(); RPGTestWorld::Destroy(World); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Wearer = World->SpawnActor<ARPGStunTestCharacter>();
	if (!TestNotNull(TEXT("Wearer"), Wearer)) return false;
	Wearer->GetRPGAbilitySystemComponent()->InitAbilityActorInfo(Wearer, Wearer);
	auto* Equipment = Wearer->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	auto* Catalog = Instance->GetSubsystem<UDataManager>();
	const FRPGItemOwnerRef Owner{ERPGItemOwnerType::Character, FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower)};
	auto MakeRecord = [&](const TCHAR* Suffix, EEquipmentSlotType Slot)
	{
		FPrimaryAssetId Id(TEXT("RPGItemDefinition"), FName(FString(TEXT("GameItem.Equipment.Progression.")) + Suffix));
		auto* Definition = Catalog->FindNativeItemDefinition(Id);
		auto* Fragment = Definition ? Definition->FindFragmentByClass<URPGItemEquipmentDefinitionFragment>() : nullptr;
		TestTrue(TEXT("Authored wearable resolves"), Fragment && Fragment->EquippedActorClass.LoadSynchronous() &&
			Fragment->EquippedActorClass.Get()->IsChildOf(ARPGWearableArmor::StaticClass()));
		FRPGItemInstanceState State;
		FRPGItemInstanceState::TryRestore(FGuid::NewGuid(), 1, 1, {}, {}, State);
		FRPGItemRecord Result;
		FRPGItemRecord::TryRestore(Id, 1, Owner, {ERPGItemContainerType::Equipment, Owner.OwnerId, static_cast<int32>(Slot)},
			State, 1, ERPGItemLifecycleState::Active, {}, Result);
		return Result;
	};
	auto* Body = Wearer->GetMesh();
	auto* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	auto* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Blueprints/Character/Player/Manny/Animations/WarriorIdle1.WarriorIdle1"));
	if (!TestTrue(TEXT("Manny and animation"), Manny && Idle && Catalog && Equipment)) return false;
	Body->SetSkeletalMeshAsset(Manny);
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	Body->PlayAnimation(Idle, true);
	Body->TickAnimation(.2f, false);
	Body->RefreshBoneTransforms();
	const auto Chest = MakeRecord(TEXT("Starter.Chest"), EEquipmentSlotType::Chest);
	const auto Gloves = MakeRecord(TEXT("Starter.Gloves"), EEquipmentSlotType::Hands);
	const auto NextChest = MakeRecord(TEXT("Target.Chest"), EEquipmentSlotType::Chest);
	const auto NextGloves = MakeRecord(TEXT("Target.Gloves"), EEquipmentSlotType::Hands);
	auto SnapshotActor = [&](EEquipmentSlotType Slot) -> AActor*
	{
		FRPGEquipmentSnapshot Snapshot;
		return Equipment->FindSnapshotInSlot(Slot, Snapshot) ? Snapshot.EquippedActor.Get() : nullptr;
	};
	FString ScreenshotDirectory;
	auto Capture = [&](const TCHAR* Name)
	{
		if (!FParse::Value(FCommandLine::Get(), TEXT("WearableArmorScreenshots="), ScreenshotDirectory)) return;
		FRPGEquipmentPortrait Portrait;
		Portrait.Draw(*Wearer, .8f);
		FAssetCompilingManager::Get().FinishAllCompilation();
		IStreamingManager::Get().StreamAllResources(5.f);
		FImage Image;
		TestTrue(TEXT("Equipment window portrait saved"), FImageUtils::GetRenderTargetImage(Portrait.Draw(*Wearer, .8f), Image) &&
			FImageUtils::SaveImageByExtension(*(ScreenshotDirectory / Name), Image));
	};
	Capture(TEXT("Manny.png"));
	if (!TestTrue(TEXT("Equip both parts"), Equipment->Reconcile(Owner, {Chest, Gloves}, *Catalog))) return false;
	auto* Torso = SnapshotActor(EEquipmentSlotType::Chest);
	auto* Hands = SnapshotActor(EEquipmentSlotType::Hands);
	if (!TestTrue(TEXT("Separate worn actors"), IsValid(Torso) && IsValid(Hands) && Torso != Hands)) return false;
	auto CheckPart = [&](AActor* Actor, FName Bone)
	{
		auto* Part = Cast<USkeletalMeshComponent>(Actor->GetRootComponent());
		return Part && Part->GetSkeletalMeshAsset() && Part->IsVisible() && Actor->GetIsReplicated() &&
			Part->GetAttachParent() == Body && Part->LeaderPoseComponent.Get() == Body &&
			Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision && Part->GetBoneIndex(Bone) != INDEX_NONE &&
			Part->GetSocketTransform(Bone).Equals(Body->GetSocketTransform(Bone), .01f);
	};
	TestTrue(TEXT("Armor tracks chest and both hands"), CheckPart(Torso, TEXT("spine_03")) &&
		CheckPart(Hands, TEXT("hand_l")) && CheckPart(Hands, TEXT("hand_r")));
	Capture(TEXT("Armor.png"));
	Equipment->Reconcile(Owner, {Chest, Gloves}, *Catalog);
	TestTrue(TEXT("Repeat snapshot keeps worn actors"), SnapshotActor(EEquipmentSlotType::Chest) == Torso &&
		SnapshotActor(EEquipmentSlotType::Hands) == Hands);
	if (!TestTrue(TEXT("Unequip only chest"), Equipment->Reconcile(Owner, {Gloves}, *Catalog))) return false;
	TestTrue(TEXT("Only chest removed"), !IsValid(Torso) && SnapshotActor(EEquipmentSlotType::Hands) == Hands);
	if (!TestTrue(TEXT("Replace gloves and restore chest"), Equipment->Reconcile(Owner, {NextChest, NextGloves}, *Catalog))) return false;
	TestTrue(TEXT("Target gear replaces starter visuals"), !IsValid(Hands) &&
		IsValid(SnapshotActor(EEquipmentSlotType::Hands)) && IsValid(SnapshotActor(EEquipmentSlotType::Chest)));
	TestTrue(TEXT("Clear all equipped actors"), Equipment->Reconcile(Owner, {}, *Catalog) &&
		!SnapshotActor(EEquipmentSlotType::Chest) && !SnapshotActor(EEquipmentSlotType::Hands));
	return true;
}
#endif
