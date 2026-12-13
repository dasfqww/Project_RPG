#pragma once

#include "Ability/Player/RPGGameplayAbility_WeaponStance.h"
#include "AIController.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Misc/PackageName.h"
#include "Engine/StreamableManager.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/Definition/RPGItemDefinition.h"
#include "Item/Definition/RPGItemDefinitionFragments.h"
#include "Item/Weapon/RPGSpearShieldWeapon.h"
#include "Manager/DataManager.h"
#include "Misc/AutomationTest.h"
#include "RPGGameplayTags.h"
#include "Tests/RPGTestWorldCleanup.h"

// Start at the server equipment record. The normal reconciler resolves the saved
// definition, spawns its actor and publishes the change to the player's loadout.
struct FRPGSpearShieldTestWorld
{
	TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GEngine)};
	UWorld* World = nullptr;
	ARPGPlayer* Player = nullptr;
	URPGAbilitySystemComponent* ASC = nullptr;
	URPGPlayerWeaponLoadoutComponent* Loadout = nullptr;
	URPGAuthoritativeEquipmentComponent* Equipment = nullptr;
	FRPGItemOwnerRef Owner{ERPGItemOwnerType::Character, TEXT("d775cceb-95ec-465e-83d1-386fd496e947")};
	uint64 Frame = GFrameCounter;

	~FRPGSpearShieldTestWorld()
	{
		if (World)
		{
			Instance->Shutdown();
			RPGTestWorld::Destroy(World);
		}
	}

	bool Initialize(FAutomationTestBase& Test)
	{
		Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
		World = Instance->GetWorld();
		if (!Test.TestNotNull(TEXT("Standalone world"), World)) return false;
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Player = World->SpawnActor<ARPGPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator, Params);
		auto* Team = World->SpawnActor<AAIController>();
		if (!Test.TestNotNull(TEXT("Player"), Player) || !Test.TestNotNull(TEXT("Source team"), Team)) return false;
		Team->SetGenericTeamId(FGenericTeamId(0));
		// Native ARPGPlayer has no startup BP. Supply the owner/controller pair
		// used by the team interface without executing the blueprint possession flow.
		auto* ControllerField = FindFProperty<FObjectProperty>(APawn::StaticClass(), TEXT("Controller"));
		if (!Test.TestNotNull(TEXT("Controller property"), ControllerField)) return false;
		ControllerField->SetObjectPropertyValue_InContainer(Player, Team);
		Team->SetPawn(Player);
		auto* Mesh = LoadObject<USkeletalMesh>(nullptr,
			TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
		auto* ABP = LoadClass<UAnimInstance>(nullptr,
			TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
		if (!Test.TestNotNull(TEXT("Player mesh"), Mesh) || !Test.TestNotNull(TEXT("Common player ABP"), ABP)) return false;
		Player->GetMesh()->SetSkeletalMesh(Mesh);
		Player->GetMesh()->SetAnimInstanceClass(ABP);
		Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Player->GetCharacterMovement()->DisableMovement();
		ASC = Player->GetRPGAbilitySystemComponent();
		ASC->InitAbilityActorInfo(Player, Player);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackSpeedAttribute(), 1.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 1.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetCriticalChanceAttribute(), 0.f);
		FGameplayAbilitySpec Stance(URPGGameplayAbility_WeaponStance::StaticClass(), 1);
		Stance.SourceObject = Player;
		Stance.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_EquipWeapon);
		ASC->GiveAbility(Stance);
		Equipment = Player->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
		Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
		return Test.TestNotNull(TEXT("Authoritative equipment"), Equipment) && Test.TestNotNull(TEXT("Active loadout"), Loadout);
	}

	ARPGPlayerWeapon* Equip(FAutomationTestBase& Test, const TCHAR* DefinitionName)
	{
		const FString Path = FString::Printf(TEXT("/Game/Blueprints/GameData/Item/Weapons/%s.%s"), DefinitionName, DefinitionName);
		auto* Definition = LoadObject<URPGItemDefinition>(nullptr, *Path);
		if (!Test.TestNotNull(Path, Definition)) return nullptr;
		const auto* Fragment = Definition->FindFragmentByClass<URPGItemEquipmentDefinitionFragment>();
		if (!Test.TestNotNull(TEXT("Equipment fragment"), Fragment)
			|| !Test.TestNotNull(TEXT("Saved actor class"), Fragment->EquippedActorClass.LoadSynchronous())) return nullptr;
		const FRPGItemLocation Slot{ERPGItemContainerType::Equipment, Owner.OwnerId, static_cast<int32>(EEquipmentSlotType::Weapon_Primary_R)};
		FRPGItemInstanceState State;
		FRPGItemRecord Record;
		if (!Test.TestTrue(TEXT("Create equipped item record"), FRPGItemInstanceState::TryRestore(FGuid::NewGuid(), 19, 1, {}, {}, State)
			&& FRPGItemRecord::TryRestore(Definition->GetPrimaryAssetId(), Definition->GetDefinitionVersion(), Owner, Slot, State, 1,
				ERPGItemLifecycleState::Active, {}, Record))) return nullptr;
		auto* Data = Instance->GetSubsystem<UDataManager>();
		if (!Test.TestNotNull(TEXT("Native item registry"), Data)) return nullptr;
		FString Error;
		if (!Equipment->Reconcile(Owner, { Record }, *Data, &Error))
		{
			Test.AddError(Path + TEXT(" equipment reconciliation failed: ") + Error);
			return nullptr;
		}
		FRPGEquipmentSnapshot Snapshot;
		if (!Test.TestTrue(TEXT("Active slot carries the reconciled item"),
			Equipment->FindSnapshotInSlot(EEquipmentSlotType::Weapon_Primary_R, Snapshot) && Snapshot.ItemId == Record.GetItemId()
			&& Snapshot.EquippedActor == Loadout->GetPresentationWeapon())) return nullptr;
		// This synchronous fixture does not pump the engine async tick between equip and input.
		// Wait only for requests made by the loadout, without loading missing packs ourselves.
		auto* Weapon = Loadout->GetPresentationWeapon();
		for (const auto& Spec : ASC->GetActivatableAbilities())
		{
			const auto* Source = Cast<IRPGWeaponMontageSource>(Spec.Ability);
			if (!Source || Spec.SourceObject.Get() != Weapon) continue;
			const auto MontagePath = Source->GetWeaponMontagePath();
			if (!FPackageName::DoesPackageExist(MontagePath.GetLongPackageName())) continue;
			TArray<TSharedRef<FStreamableHandle>> Handles;
			UAssetManager::GetStreamableManager().GetActiveHandles(MontagePath, Handles);
			if (!Test.TestFalse(MontagePath.ToString() + TEXT(" requested on equip"), Handles.IsEmpty())) return nullptr;
			for (const auto& Handle : Handles) Handle->WaitUntilComplete();
			if (!Test.TestNotNull(MontagePath.ToString(), IRPGWeaponMontageSource::FindReadyMontage(MontagePath))) return nullptr;
		}
		return Weapon;
	}

	void Tick(int32 Count)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> TickFrame(GFrameCounter, Frame);
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
	}
};
