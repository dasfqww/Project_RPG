// Fill out your copyright notice in the Description page of Project Settings.


#include "Controller/RPGPlayerController.h"
#include "Actor/Narrative/RPGNarrativeNPC.h"
#include "UI/Narrative/RPGQuestJournal.h"
#include "UI/Narrative/RPGQuestRoute.h"
#include "EnhancedActionKeyMapping.h"
#include "Actor/Narrative/RPGNarrativeInvestigation.h"
#include "AI/RPGBossGrabHold.h"
#include "InputKeyEventArgs.h"
#include "Component/Combat/RPGJustGuardComponent.h"
#include "RegionTravel/RPGRegionTravelComponent.h"
#include "Item/Loot/RPGLootInteractionComponent.h"
#include "Controller/RPGInputMappingClone.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Online/RPGSteamAuthSubsystem.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Input/RPGInputBindingRestoreView.h"
#include "Input/RPGPanelShortcutComponent.h"
#include "UI/Option/RPGInputOptionsRuntime.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "Component/RPGInputComponent.h"
#include "RPGGameplayTags.h"
#include "RPGInputTags.h"
#include "Character/RPGPlayer.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "UI/HUD/RPGHUD.h"
#include "UI/Minimap/RPGPlayerMinimap.h"
#include "UI/Inventory/Equipment/RPGEquipmentWidget.h"
#include "UI/Inventory/RPGItemCodex.h"
#include "UI/Inventory/Projection/RPGInventoryProjectionWidget.h"
#include "UI/Inventory/Projection/RPGRewardMailWidget.h"
#include "UI/MVVM/RPGInventoryProjectionViewModel.h"
#include "Component/RPGInventoryProjectionComponent.h"
#include "Component/RPGDungeonPartyCombatComponent.h"
#include "UI/Content/RPGDungeonPartyCombatWidget.h"
#include "Component/RPGItemCommandComponent.h"
#include "Item/PickUp/RPGPickUpBase.h"
#include "Components/WidgetComponent.h"
#include "UI/RPGItemNameWidget.h"
#include "Item/RPGItemBase.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Component/UI/QuickSlotComponent.h"
#include "UI/ActionBar/RPGActionBarContext.h"
#include "Skill/QuickSlot/RPGQuickSlotInputBindings.h"
#include "Framework/Application/SlateApplication.h"
#include "Component/UI/RPGSkillWindowComponent.h"
#include "UI/Skill/RPGSkillWindow.h"
#include "UI/RPGWindowInputState.h"
#include "Manager/UIManager.h"
#include "Actor/Content/RPGContentEntryActor.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "UI/Content/RPGContentEntryWidget.h"
#include "UI/MessageBox/RPGMessageBox.h"
#include "UI/RPGWindowPlacement.h"
#include "Input/Events.h"
#include "UObject/StrongObjectPtr.h"
#include "Settings/RPGGameUserSettings.h"
#include "GameState/RPGBossBattleGameState.h"
#include "GameMode/RPGBossBattleGameMode.h"
#include "UI/RPGWidgetBase.h"
#include "UI/Content/RPGBossBattleInfoWidget.h"
#include "UI/RPGBossBattleRetryBinding.h"
#include "UI/Content/RPGDungeonResultActionsWidget.h"
#include "Player/RPGPlayerState.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#if !UE_BUILD_SHIPPING
#include "Tests/RPGItemCommandE2EProbeComponent.h"
#include "Tests/RPGSkillNetworkE2EProbeComponent.h"
#include "Tests/RPGMovementSecurityE2EProbeComponent.h"
#include "Tests/RPGTargetDataWireProbe.h"
#include "Tests/RPGBossMapE2EProbeComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#endif

#include "RPGDebugHelper.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Engine/GameInstance.h"
#include "Engine/OverlapResult.h"
#include "Component/UI/RPGInteractionProgressComponent.h"
#include "Narrative/RPGNarrativeInvestigationComponent.h"
#include "Narrative/RPGNarrativeProgressComponent.h"
#include "Riding/RPGRidingComponent.h"
#include "Riding/RPGRidingSessionComponent.h"
#include "UI/Riding/RPGMountQuickSlots.h"
#include "UI/ItemQuickSlot/RPGItemQuickSlotBar.h"
#include "Riding/RPGRidingLocalInteractionComponent.h"
#include "Riding/RPGRidingTimedInteractionComponent.h"
#include "Widgets/Layout/Anchors.h"

ARPGPlayerController::ARPGPlayerController()
{
	InputBindingTransactions = MakeShared<FRPGInputBindingTransactions>(*this);
	CreateDefaultSubobject<URPGRegionTravelComponent>(TEXT("RegionTravel"));
	InteractionProgress = CreateDefaultSubobject<URPGInteractionProgressComponent>(TEXT("InteractionProgress"));
	CreateDefaultSubobject<URPGLootInteractionComponent>(TEXT("LootInteraction"));
	CreateDefaultSubobject<URPGRidingLocalInteractionComponent>(TEXT("RidingLocalInteraction"));
	CreateDefaultSubobject<URPGRidingTimedInteractionComponent>(TEXT("RidingTimedInteraction"));
	CreateDefaultSubobject<URPGNarrativeInvestigationComponent>(TEXT("NarrativeInvestigation"));
	CreateDefaultSubobject<URPGNarrativeProgressComponent>(TEXT("NarrativeProgress"));
	PlayerTeamID = FGenericTeamId(0);
	BossVictoryWidgetClass = TSoftClassPtr<URPGWidgetBase>(FSoftObjectPath(TEXT(
		"/Game/Blueprints/UI/GameContents/BossBattle/WBP_VictoryWidget.WBP_VictoryWidget_C")));
	BossDefeatWidgetClass = TSoftClassPtr<URPGWidgetBase>(FSoftObjectPath(TEXT(
		"/Game/Blueprints/UI/GameContents/BossBattle/WBP_DefeatWidget.WBP_DefeatWidget_C")));
	InventoryProjectionWidgetClass =
		TSoftClassPtr<URPGInventoryProjectionWidget>(
			FSoftObjectPath(TEXT(
				"/Game/Blueprints/UI/Inventory/Projection/"
				"WBP_InventoryProjection.WBP_InventoryProjection_C")));
	EquipmentProjectionWidgetClass =
		TSoftClassPtr<URPGInventoryProjectionWidget>(
			FSoftObjectPath(TEXT(
				"/Game/Blueprints/UI/Equipment/Projection/"
				"WBP_EquipmentProjection.WBP_EquipmentProjection_C")));
	RewardMailWidgetClass = TSoftClassPtr<URPGRewardMailWidget>(FSoftObjectPath(TEXT(
		"/Game/Blueprints/UI/Inventory/Projection/WBP_RewardMail.WBP_RewardMail_C")));
	CreateDefaultSubobject<URPGInventoryProjectionComponent>(
		TEXT("InventoryProjection"));
	CreateDefaultSubobject<URPGDungeonPartyCombatComponent>(TEXT("DungeonPartyCombat"));
	ItemCommandComponent = CreateDefaultSubobject<URPGItemCommandComponent>(
		TEXT("ItemCommands"));
	SkillWindowComponent = CreateDefaultSubobject<URPGSkillWindowComponent>(TEXT("SkillWindow"));
	CreateDefaultSubobject<URPGPanelShortcutComponent>(TEXT("PanelShortcuts"));
	WindowInputState = MakeShared<FRPGWindowInputState>();
	SkillWindowComponent->SetWindowInputState(WindowInputState.ToSharedRef());
#if !UE_BUILD_SHIPPING
	CreateDefaultSubobject<URPGItemCommandE2EProbeComponent>(
		TEXT("ItemCommandE2EProbe"));
	CreateDefaultSubobject<URPGSkillNetworkE2EProbeComponent>(
		TEXT("SkillNetworkE2EProbe"));
	CreateDefaultSubobject<URPGMovementSecurityE2EProbeComponent>(
		TEXT("MovementSecurityE2EProbe"));
	CreateDefaultSubobject<URPGTargetDataWireProbeComponent>(TEXT("TargetDataWireProbe"));
	if (FParse::Param(FCommandLine::Get(), TEXT("RPGBossMapE2E")))
	{
		CreateDefaultSubobject<URPGBossMapE2EProbeComponent>(TEXT("BossMapE2EProbe"));
	}
#endif
}

void ARPGPlayerController::UpdateInputMappings()
{
	InputBindingTransactions->UpdateInputMappings();
}

void ARPGPlayerController::ApplyKeyMapping(FGameplayTag InTag, FKey NewKey)
{
	InputBindingTransactions->ApplyKeyMapping(InTag, NewKey);
}

bool ARPGPlayerController::TryApplyKeyBinding(FGameplayTag InTag, FKey DefaultKey, FKey NewKey, FText& OutError)
{
	return InputBindingTransactions->TryApplyKeyBinding(InTag, DefaultKey, NewKey, OutError);
}

bool ARPGPlayerController::TryApplyKeyBindingWithPolicy(FGameplayTag InTag, FKey DefaultKey, FKey NewKey,
	TFunctionRef<bool(FText&)> ValidatePolicy, FText& OutError)
{
	return InputBindingTransactions->TryApplyKeyBindingWithPolicy(InTag, DefaultKey, NewKey, ValidatePolicy, OutError);
}

bool ARPGPlayerController::TryRestoreDefaultKeyBindings(const TArray<FRPGKeyMapping>& ExpectedBindings,
	TFunctionRef<bool(const FRPGInputBindingRestoreView&, FText&)> ValidatePolicy, FText& OutError)
{
	return InputBindingTransactions->TryRestoreDefaultKeyBindings(ExpectedBindings, ValidatePolicy, OutError);
}

bool ARPGPlayerController::TryRestoreDefaultKeyBindingsWithAdditional(const TArray<FRPGKeyMapping>& ExpectedBindings,
	TFunctionRef<bool(const FRPGInputBindingRestoreView&, FText&)> ValidatePolicy,
	const FRPGInputBindingRestoreExtension& Additional, FText& OutError)
{
	return InputBindingTransactions->TryRestoreDefaultKeyBindingsWithAdditional(ExpectedBindings, ValidatePolicy, Additional, OutError);
}

FKey ARPGPlayerController::GetCurrentKeyForBinding(FGameplayTag InTag, FKey DefaultKey) const
{
	return InputBindingTransactions->GetCurrentKeyForBinding(InTag, DefaultKey);
}

FKey ARPGPlayerController::GetCurrentKeyForTag(FGameplayTag InTag) const
{
	return InputBindingTransactions->GetCurrentKeyForTag(InTag);
}

APlayerController& ARPGPlayerController::GetInputBindingController() const { return *const_cast<ARPGPlayerController*>(this); }
UDataAsset_InputConfig* ARPGPlayerController::GetInputBindingConfig() const { return InputConfigDataAsset; }
UInputMappingContext* ARPGPlayerController::GetRebuiltInputContext() const { return SkillQuickSlotInputContext.Get(); }
UQuickSlotComponent* ARPGPlayerController::GetInputQuickSlots() const { return QuickSlotComponent; }
URPGSkillWindowComponent* ARPGPlayerController::GetInputSkillWindow() const { return SkillWindowComponent; }

FGenericTeamId ARPGPlayerController::GetGenericTeamId() const
{
	return PlayerTeamID;
}

void ARPGPlayerController::SetSkillLockedTarget(AActor* InTarget)
{
	SkillLockedTarget = IsValid(InTarget) ? InTarget : nullptr;
}

AActor* ARPGPlayerController::GetSkillLockedTarget() const
{
	return SkillLockedTarget.IsValid() ? SkillLockedTarget.Get() : nullptr;
}

void ARPGPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SkillLockedTarget.Reset();
	RefreshControlledPawnReferences();
}

void ARPGPlayerController::OnRep_Pawn()
{
	Super::OnRep_Pawn();
	RefreshControlledPawnReferences();
}

void ARPGPlayerController::OnUnPossess()
{
	ReleaseWeaponJump();
	if (IsInteracting()) EndInteract();
	Super::OnUnPossess();
}

void ARPGPlayerController::ClientRestart_Implementation(APawn* NewPawn)
{
	Super::ClientRestart_Implementation(NewPawn);
	// ClientRestart can set Pawn directly, bypassing OnRep_Pawn. The engine
	// assigns Pawn.Controller only after AcknowledgePossession, so bind here
	// after Super, once both sides of the owning-client relationship are ready.
	RefreshControlledPawnReferences();
}

AActor* ARPGPlayerController::FindNearbyInteraction()
{
	if (!PlayerCharacter || GetPawn() != PlayerCharacter) return nullptr;
	FVector Center = PlayerCharacter->GetActorLocation();
	TArray<FOverlapResult> OverlapResults;
	FCollisionObjectQueryParams ObjectQueryParams(ECollisionChannel::ECC_WorldDynamic);
	FCollisionShape CollisionShape;
	CollisionShape.SetSphere(PickupCheckRadius);
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(PlayerCharacter);

	bool bHasOverlapped = GetWorld()->OverlapMultiByObjectType(OverlapResults, Center, FQuat::Identity, ObjectQueryParams, CollisionShape, QueryParams);

	if (bHasOverlapped)
	{
		AActor* ClosestInteractable = nullptr;
		float MinDistanceSquared = FLT_MAX;

		for (const FOverlapResult& Result : OverlapResults)
		{
			AActor* OverlappedActor = Result.GetActor();
			if (!OverlappedActor) continue;

			if (const auto* Interaction = Cast<IInteractionInterface>(OverlappedActor); Interaction && Interaction->CanOfferInteraction())
			{
                const auto* Object = Cast<ARPGNarrativeInvestigation>(OverlappedActor);
                const auto* Person = Cast<ARPGNarrativeNPC>(OverlappedActor);
                if (Object || Person)
                {
                    if ((Object && !Object->WithinReach(*PlayerCharacter)) || (Person && !Person->CanInteractWith(this))) continue;
                    FCollisionQueryParams Sight(SCENE_QUERY_STAT(QuestFocus), false, PlayerCharacter);
                    Sight.AddIgnoredActor(OverlappedActor);
                    if (GetWorld()->LineTraceTestByChannel(PlayerCharacter->GetPawnViewLocation(),
                        OverlappedActor->GetActorLocation(), ECC_Visibility, Sight)) continue;
                }
				float DistanceSquared = FVector::DistSquared(PlayerCharacter->GetActorLocation(), OverlappedActor->GetActorLocation());
				if (DistanceSquared < MinDistanceSquared)
				{
					MinDistanceSquared = DistanceSquared;
					ClosestInteractable = OverlappedActor;
				}
			}
		}

        return ClosestInteractable;
    }
    return nullptr;
}

void ARPGPlayerController::PerformInteractionCheck_Around()
{
    if (AActor* Target = FindNearbyInteraction())
    {
        if (InteractionData.CurrentInteractable != Target) FoundInteractable(Target);
    }
    else NoInteractableFound();
}

void ARPGPlayerController::FoundInteractable(AActor* NewInteractable)
{
	if (IsInteracting()) EndInteract();
	
	if (InteractionData.CurrentInteractable)
	{
		TargetInteractable = InteractionData.CurrentInteractable;
		TargetInteractable->EndFocus();
	}

	InteractionData.CurrentInteractable = NewInteractable;
	TargetInteractable = NewInteractable;
	TargetInteractable->BeginFocus();
}

void ARPGPlayerController::NoInteractableFound()
{
	if (IsInteracting()) EndInteract();

	if (InteractionData.CurrentInteractable)
	{
		if (IsValid(TargetInteractable.GetObject())) TargetInteractable->EndFocus();
		if (HUD) HUD->HideInteractionWidget();
		InteractionData.CurrentInteractable = nullptr;
		TargetInteractable = nullptr;
	}
}

void ARPGPlayerController::BeginInteract()
{
	if (IsInteracting() || ContentEntryPopup || GameplayAbandonmentWidget) return;
	PerformInteractionCheck_Around();
	if (InteractionData.CurrentInteractable && IsValid(TargetInteractable.GetObject()))
	{
		if (WindowInputState->HasOpenWindows() && !InteractionData.CurrentInteractable->IsA<ARPGContentEntryActor>()) return;
		TWeakObjectPtr<UObject> StartedTarget(TargetInteractable.GetObject());
		TWeakObjectPtr<APawn> StartedPawn(GetPawn());
		const uint64 Generation = ++InteractionGeneration;
		const float Duration = TargetInteractable->InteractableData.InteractionDuration;
		if (!FMath::IsFinite(Duration) || Duration < 0.f) { EndInteract(); return; }
		if (!FMath::IsNearlyZero(Duration, .1f))
		{
			auto* Timed = FindComponentByClass<URPGRidingTimedInteractionComponent>();
			const TWeakObjectPtr<ARPGPlayerController> Self(this);
			const TWeakObjectPtr<AActor> Target(Cast<AActor>(StartedTarget.Get()));
			if (!Timed || !Target.IsValid() || !Timed->Begin(*Target.Get(),
				[Self, Target, StartedPawn, Generation](float ApprovedDuration)
				{ if (auto* PC = Self.Get()) PC->StartTimedInteraction(Generation, StartedPawn.Get(), Target.Get(), ApprovedDuration); },
				[Self, Target, StartedPawn, Generation]
				{ if (auto* PC = Self.Get()) PC->CompleteInteraction(Generation, StartedPawn.Get(), Target.Get()); },
				[Self, Generation]
				{ if (auto* PC = Self.Get(); PC && PC->InteractionGeneration == Generation) PC->EndInteract(); }))
				if (InteractionGeneration == Generation) EndInteract();
			return;
		}
		TargetInteractable->BeginInteract();
		if (InteractionGeneration != Generation || !StartedTarget.IsValid() || StartedTarget.Get() != TargetInteractable.GetObject() || StartedPawn.Get() != GetPawn()) return;
		// A Begin callback cannot promote an immediate interaction into an unapproved hold.
		if (!FMath::IsFinite(TargetInteractable->InteractableData.InteractionDuration)
			|| !FMath::IsNearlyZero(TargetInteractable->InteractableData.InteractionDuration, .1f)) { EndInteract(); return; }
		Interact();
	}
}

bool ARPGPlayerController::MatchesInteraction(uint64 Generation, APawn* InPawn, AActor* Target) const
{
	return InteractionGeneration == Generation && IsValid(InPawn) && GetPawn() == InPawn && IsValid(Target)
		&& InteractionData.CurrentInteractable == Target && TargetInteractable.GetObject() == Target;
}

void ARPGPlayerController::StartTimedInteraction(uint64 Generation, APawn* InPawn, AActor* Target, float Duration)
{
	if (!MatchesInteraction(Generation, InPawn, Target)) { if (InteractionGeneration == Generation) EndInteract(); return; }
	TargetInteractable->BeginInteract();
	if (!MatchesInteraction(Generation, InPawn, Target)) { if (InteractionGeneration == Generation) EndInteract(); return; }
	if (TargetInteractable->InteractableData.InteractionDuration != Duration) { EndInteract(); return; }
	const TWeakObjectPtr<ARPGPlayerController> Self(this);
	FTimerDelegate Finish;
	Finish.BindLambda([Self, Generation]
		{ if (auto* PC = Self.Get(); PC && PC->InteractionGeneration == Generation) PC->Interact(); });
	GetWorldTimerManager().SetTimer(TimerHandle_Interaction, Finish, Duration, false);
	InteractionProgress->BeginInteraction(InPawn, Target, TargetInteractable->InteractableData.Action, Duration);
}

void ARPGPlayerController::EndInteract()
{
	++InteractionGeneration;
	if (auto* Timed = FindComponentByClass<URPGRidingTimedInteractionComponent>()) Timed->Cancel();
	if (auto* Gate = FindComponentByClass<URPGRidingLocalInteractionComponent>()) Gate->Cancel();
	const auto PreviousTarget = TargetInteractable;
	TStrongObjectPtr<UObject> KeepTargetAlive(PreviousTarget.GetObject());
	GetWorldTimerManager().ClearTimer(TimerHandle_Interaction);
	InteractionProgress->EndInteraction(ERPGActionProgressEndReason::Cancelled);
	if (IsValid(PreviousTarget.GetObject())) PreviousTarget->EndInteract();
}

void ARPGPlayerController::Interact()
{
	if (auto* Timed = FindComponentByClass<URPGRidingTimedInteractionComponent>(); Timed && Timed->HasRequest())
	{
		if (Timed->IsActive()) { GetWorldTimerManager().ClearTimer(TimerHandle_Interaction); Timed->Finish(); }
		return;
	}
	CompleteInteraction(InteractionGeneration, GetPawn(), Cast<AActor>(TargetInteractable.GetObject()));
}

void ARPGPlayerController::CompleteInteraction(uint64 Generation, APawn* InPawn, AActor* Target)
{
	if (!MatchesInteraction(Generation, InPawn, Target)) { if (InteractionGeneration == Generation) EndInteract(); return; }
	const auto CompletedTarget = TargetInteractable;
	TStrongObjectPtr<UObject> KeepTargetAlive(CompletedTarget.GetObject());
	GetWorldTimerManager().ClearTimer(TimerHandle_Interaction);
	InteractionProgress->EndInteraction(ERPGActionProgressEndReason::Completed);
	if (MatchesInteraction(Generation, InPawn, Target)) CompletedTarget->Interact(this);
}

bool ARPGPlayerController::IsInteracting() const
{
	const auto* Gate = FindComponentByClass<URPGRidingLocalInteractionComponent>();
	const auto* Timed = FindComponentByClass<URPGRidingTimedInteractionComponent>();
	return GetWorldTimerManager().IsTimerActive(TimerHandle_Interaction) || (Gate && Gate->IsPending()) || (Timed && Timed->HasRequest());
}

bool ARPGPlayerController::CanCallQuickSlotMount() const
{
    if (!IsLocalController() || !GetLocalPlayer() || bItemPresentationEnded
        || ContentEntryPopup || GameplayAbandonmentWidget || WindowInputState->HasOpenWindows()
        || (HUD && (HUD->bIsMenuVisible || HUD->bIsOptionMenuVisible))
        || (FSlateApplication::IsInitialized() && FSlateApplication::Get().AnyMenusVisible())) return false;

    const APawn* CurrentPawn = GetPawn();
    const auto* Riding = CurrentPawn ? CurrentPawn->FindComponentByClass<URPGRidingComponent>() : nullptr;
    const auto* PS = CurrentPawn ? CurrentPawn->GetPlayerState() : nullptr;
    const auto* Session = PS ? PS->FindComponentByClass<URPGRidingSessionComponent>() : nullptr;
    if (!IsValid(Riding) || !Riding->IsRegistered() || !Session) return false;
    if (Session->GetOwnedMountIds().IsEmpty()) return false;

    const auto State = Riding->GetRidingState();
    return State.Key.RiderEpoch.IsValid() && RPGRiding::IsCanonical(State) && State.Mode == ERPGRidingMode::OnFoot;
}

void ARPGPlayerController::CallQuickSlotMount(int32 SlotIndex)
{
    if (!CanCallQuickSlotMount()) return;
    const FString MountId = RPGMountQuickSlots::Read(this, SlotIndex);
    const auto* Session = RPGMountQuickSlots::FindSession(this);
    if (Session && Session->GetOwnerState().bReady && Session->GetOwnedMountIds().Contains(MountId))
        GetPawn()->FindComponentByClass<URPGRidingComponent>()->RequestSetMounted(
            true, {ERPGRidingSelectorKind::Specific, MountId});
}

void ARPGPlayerController::PressSkillSlot(const int32 SlotIndex)
{
	if (WindowInputState->HasOpenWindows()) return;
	// Key remapping can introduce conflicts after SetupInputComponent bound the
	// delegates. Recheck the live data before either conflicting action fires.
	if (!FRPGQuickSlotInputBindings::Read(InputConfigDataAsset).ContainsByPredicate(
		[SlotIndex](const auto& Binding) { return Binding.bIsSkillSlot && Binding.SlotIndex == SlotIndex; })) return;
	if (APawn* PlayerPawn = GetPawn())
	{
		if (UQuickSlotComponent* QuickSlotComp = PlayerPawn->FindComponentByClass<UQuickSlotComponent>())
			QuickSlotComp->BeginUseSkillSlot(SlotIndex);
	}
}

void ARPGPlayerController::ReleaseSkillSlot(const int32 SlotIndex)
{
	if (APawn* PlayerPawn = GetPawn())
	{
		if (UQuickSlotComponent* QuickSlotComp = PlayerPawn->FindComponentByClass<UQuickSlotComponent>())
			QuickSlotComp->EndUseSkillSlot(SlotIndex);
	}
}

void ARPGPlayerController::UseItemSlot(int32 SlotIndex)
{
	if (WindowInputState->HasOpenWindows()) return;
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().AnyMenusVisible()) return;
    const auto* PlayerHUD = Cast<ARPGHUD>(GetHUD());
    const auto* ItemBar = PlayerHUD ? PlayerHUD->GetItemQuickSlotBar() : nullptr;
    if (!RPGMountQuickSlots::Read(this, SlotIndex).IsEmpty())
    {
        CallQuickSlotMount(SlotIndex);
        return;
    }
    if (ItemBar && ItemBar->IsMountCollectionOpen()) return;
	if (APawn* PlayerPawn = GetPawn())
	{
		if (UQuickSlotComponent* QuickSlotComp = PlayerPawn->FindComponentByClass<UQuickSlotComponent>())
			QuickSlotComp->UseItemSlot(SlotIndex, this);
	}
}

void ARPGPlayerController::ToggleMountCollection()
{
    if (bItemPresentationEnded || WindowInputState->HasOpenWindows() || ContentEntryPopup ||
        GameplayAbandonmentWidget || !IsLocalController()) return;
    auto* PlayerHUD = Cast<ARPGHUD>(GetHUD());
    if (!PlayerHUD || PlayerHUD->bIsMenuVisible || PlayerHUD->bIsOptionMenuVisible) return;
    if (auto* Bar = PlayerHUD->GetItemQuickSlotBar()) Bar->ToggleMountCollection();
}

void ARPGPlayerController::EnableCameraZoom()
{
	bCanZoom = true;
}

void ARPGPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (URPGPanelShortcutComponent* Shortcuts = FindComponentByClass<URPGPanelShortcutComponent>())
	{
		const auto GetFieldMapHUD = [this]() -> UUserWidget*
		{
			const ARPGHUD* CurrentHUD = Cast<ARPGHUD>(GetHUD());
			if (!IsLocalController() || IsMoveInputIgnored() || bItemPresentationEnded || WindowInputState->HasOpenWindows()
				|| ContentEntryPopup || GameplayAbandonmentWidget || !CurrentHUD || CurrentHUD->bIsMenuVisible || CurrentHUD->bIsOptionMenuVisible
				|| FSlateApplication::Get().AnyMenusVisible()) return nullptr;
			return CurrentHUD->GetPlayerHUDWidget();
		};

		Shortcuts->Start([this](ERPGPanelShortcutAction Action)
		{
			if (bItemPresentationEnded || ContentEntryPopup || GameplayAbandonmentWidget
				|| (HUD && (HUD->bIsMenuVisible || HUD->bIsOptionMenuVisible)))
			{
				return false;
			}

			switch (Action)
			{
			case ERPGPanelShortcutAction::Inventory: ToggleInventory(); break;
			case ERPGPanelShortcutAction::Equipment: ToggleEquipmentProjection(); break;
			case ERPGPanelShortcutAction::Skills: ToggleSkillWindow(); break;
			case ERPGPanelShortcutAction::RewardMail:
				if (RewardMailWidget && WindowInputState->ContainsWindow(*RewardMailWidget))
					CloseProjectionWindow(RewardMailWidget);
				else
					ShowRewardMail();
				break;
			}
			return true;
		}, [this, GetFieldMapHUD]()
		{
			const APawn* Pawn = GetPawn();
			UUserWidget* PlayerHUD = GetFieldMapHUD();
			return Pawn && PlayerHUD && RPGPlayerMinimap::ToggleFieldOverview(*PlayerHUD, *Pawn);
		}, [this, GetFieldMapHUD](float WheelDelta)
		{
			const APawn* Pawn = GetPawn();
			UUserWidget* PlayerHUD = GetFieldMapHUD();
			return Pawn && PlayerHUD && RPGPlayerMinimap::ResizeFieldOverview(*PlayerHUD, *Pawn, WheelDelta);
		});
	}
	if (InputComponent)
	{
		InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ThisClass::ToggleEquipmentProjection).bConsumeInput = true;
		InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ThisClass::ToggleMountCollection).bConsumeInput = true;
		InputComponent->BindKey(FInputChord(EKeys::J, EModifierKey::Control), IE_Pressed,
			this, &ThisClass::OpenItemCodex).bConsumeInput = true;
	}
	if (!InputConfigDataAsset || !GetLocalPlayer()) return;
	const auto ObservePartyInputSetup = [this](const TCHAR* Phase)
	{
#if !UE_BUILD_SHIPPING
		if (!FParse::Param(FCommandLine::Get(), TEXT("RPGPartyHudInputE2E"))) return;
		const auto* Context = InputConfigDataAsset ? InputConfigDataAsset->DefaultMappingContext : nullptr;
		const auto* Source = GetSourceInputConfig();
		const auto* SourceContext = Source ? Source->DefaultMappingContext : nullptr;
		UE_LOG(LogTemp, Display, TEXT("PARTY_HUD_INPUT SETUP Phase=%s Primary=%d Source=%d NeedsPostLoad=%d"),
			Phase, Context ? Context->GetMappings().Num() : -1, SourceContext ? SourceContext->GetMappings().Num() : -1,
			Context && Context->HasAnyFlags(RF_NeedPostLoad));
#endif
	};
	ObservePartyInputSetup(TEXT("before-copy"));
	if (InputConfigDataAsset->GetOuter() != this)
	{
		SourceInputConfig = InputConfigDataAsset;
		InputConfigDataAsset = DuplicateObject<UDataAsset_InputConfig>(InputConfigDataAsset, this);
		InputConfigDataAsset->SetFlags(RF_Transient);
		ObservePartyInputSetup(TEXT("after-config-copy"));
		if (InputConfigDataAsset->DefaultMappingContext)
		{
			const UInputMappingContext* Authored = InputConfigDataAsset->DefaultMappingContext;
			InputConfigDataAsset->DefaultMappingContext = DuplicateObject<UInputMappingContext>(
				InputConfigDataAsset->DefaultMappingContext, InputConfigDataAsset);
			InputConfigDataAsset->DefaultMappingContext->SetFlags(RF_Transient);
			RPGInputMappingClone::RestoreMissingRecords(*Authored, *InputConfigDataAsset->DefaultMappingContext);
			ObservePartyInputSetup(TEXT("after-context-copy"));
		}
		// Preserve the serialized tag for existing key preferences; present the new action name.
		for (auto& Entry : InputConfigDataAsset->AbilityInputActions)
		{
			if (Entry.InputTag != RPGGameplayTags::InputTag_MustBeHeld_Block || !Entry.InputAction) continue;
			Entry.InputActionName = NSLOCTEXT("RPGJustGuard", "InputName", "Just Guard");
			// All classes share this transient base context. Existing authored mappings
			// and saved remaps take precedence; the old asset had no Block default.
			if (auto* Context = InputConfigDataAsset->DefaultMappingContext;
				Context && !Context->GetMappings().ContainsByPredicate([&Entry](const auto& Mapping)
				{ return Mapping.Action == Entry.InputAction; }))
			{
				Context->MapKey(Entry.InputAction, EKeys::C);
			}
		}
		FRPGQuickSlotInputBindings::ConfigureItemDefaults(*InputConfigDataAsset);
		if (auto* Settings = URPGGameUserSettings::GetRPGGameUserSettings())
			FRPGQuickSlotInputBindings::MigrateSavedItemBindings(*SourceInputConfig, *InputConfigDataAsset, Settings->CustomKeyMappings);
		// Input options restore against the expanded product defaults, never the old four-cell asset.
		SourceInputConfig = NewObject<UDataAsset_InputConfig>(this, NAME_None, RF_Transient);
		SourceInputConfig->NativeInputActions = InputConfigDataAsset->NativeInputActions;
		SourceInputConfig->AbilityInputActions = InputConfigDataAsset->AbilityInputActions;
		SourceInputConfig->DefaultMappingContext = InputConfigDataAsset->DefaultMappingContext
			? DuplicateObject<UInputMappingContext>(InputConfigDataAsset->DefaultMappingContext, SourceInputConfig) : nullptr;
	}

	auto* SubSystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (SubSystem && InputConfigDataAsset->DefaultMappingContext)
		SubSystem->AddMappingContext(InputConfigDataAsset->DefaultMappingContext, 0);
	ObservePartyInputSetup(TEXT("after-register"));

	URPGInputComponent* RPGInputComponent = CastChecked<URPGInputComponent>(InputComponent);

	// =========================================================================
	// [완전 자동화] 이제부터는 데이터 에셋에 액션/태그만 추가하면 자동으로 연결됩니다.
	// =========================================================================
	
	// 1. 모든 Native 입력 자동 바인딩 (리플렉션 이용)
	// 규칙: 태그 InputTag.Move -> 함수 Input_Move
	RPGInputComponent->BindNativeInputActions(InputConfigDataAsset, this);
	BoundWeaponJumpAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Blueprints/Character/Player/Input/IA_BowJump.IA_BowJump"));
	if (BoundWeaponJumpAction)
	{
		RPGInputComponent->BindAction(BoundWeaponJumpAction.Get(), ETriggerEvent::Started, this, &ThisClass::StartWeaponJump);
		RPGInputComponent->BindAction(BoundWeaponJumpAction.Get(), ETriggerEvent::Completed, this, &ThisClass::ReleaseWeaponJump);
		RPGInputComponent->BindAction(BoundWeaponJumpAction.Get(), ETriggerEvent::Canceled, this, &ThisClass::ReleaseWeaponJump);
	}
	SkillWindowComponent->BindInput(RPGInputComponent, InputConfigDataAsset);

	// Slot/action assignments come from input data; neither skills nor keys are fixed here.
	for (const FRPGQuickSlotInputBinding& Binding : FRPGQuickSlotInputBindings::Read(InputConfigDataAsset))
	{
		if (Binding.bIsSkillSlot)
		{
			RPGInputComponent->BindAction(Binding.Action, ETriggerEvent::Started, this, &ThisClass::PressSkillSlot, Binding.SlotIndex);
			RPGInputComponent->BindAction(Binding.Action, ETriggerEvent::Completed, this, &ThisClass::ReleaseSkillSlot, Binding.SlotIndex);
			RPGInputComponent->BindAction(Binding.Action, ETriggerEvent::Canceled, this, &ThisClass::ReleaseSkillSlot, Binding.SlotIndex);
		}
		else RPGInputComponent->BindAction(Binding.Action, ETriggerEvent::Started, this, &ThisClass::UseItemSlot, Binding.SlotIndex);
	}

	// 3. GAS 어빌리티 바인딩 (이미 자동화 구조)
	RPGInputComponent->BindAbilityInputAction(InputConfigDataAsset, this, &ThisClass::Input_AbilityInputPressed, &ThisClass::Input_AbilityInputReleased);

	UpdateInputMappings();
	ObservePartyInputSetup(TEXT("after-saved-bindings"));
	if (SubSystem)
	{
		if (!SkillQuickSlotInputContext.IsValid())
			SkillQuickSlotInputContext.Reset(NewObject<UInputMappingContext>(this, NAME_None, RF_Transient));
		FRPGQuickSlotInputBindings::RebuildSkillContext(InputConfigDataAsset, *SkillQuickSlotInputContext);
		// Base input remains 0, weapon input 1 and target-lock input 3.
		// Only registered skill actions override the weapon's old fixed hotkeys.
		SubSystem->AddMappingContext(SkillQuickSlotInputContext.Get(), 2);
	}
	ObservePartyInputSetup(TEXT("after-skill-context"));
}

UNetConnection* ARPGPlayerController::GetConnectionBeingCleanedUp() const
{
	return ConnectionBeingCleanedUp.Get();
}

void ARPGPlayerController::OnNetCleanup(UNetConnection* Connection)
{
	// Engine clears Player/NetConnection before Destroy -> GameMode::Logout.
	// Scope this identity to the actual cleanup stack; never cache a lost socket.
	TGuardValue<TWeakObjectPtr<UNetConnection>> CleanupScope(ConnectionBeingCleanedUp,
		TWeakObjectPtr<UNetConnection>(Connection));
	Super::OnNetCleanup(Connection);
}

void ARPGPlayerController::SetPlayer(UPlayer* InPlayer)
{
	Super::SetPlayer(InPlayer);
	if (const auto State = UUIManager::Get(this)->GetPanelState(); State && State != WindowInputState)
	{
		WindowInputState->Reset();
		WindowInputState = State;
		SkillWindowComponent->SetWindowInputState(State.ToSharedRef());
	}
}

void ARPGPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || GetViewTarget() != ControlledPawn) return;
	if (PracticeWorld != GetWorld())
	{
		PracticeWorld = GetWorld();
		FRPGQuestRoute::CollectPracticeProps(*GetWorld(), PracticeOccluders);
	}
	if (!PracticeOccluders.IsEmpty())
		FRPGQuestRoute::ProtectPracticeView(PracticeOccluders, ViewLocation, *ControlledPawn, HiddenComponents);
}

void ARPGPlayerController::BeginPlay()
{
	Super::BeginPlay();
	HUD = Cast<ARPGHUD>(GetHUD());
	RefreshControlledPawnReferences();
	UpdateBossBattlePresentation();
}

void ARPGPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseWeaponJump();
	bItemPresentationEnded = true;
	if (ContentEntryPopup) ClosePlayerModal(*ContentEntryPopup);
	CloseItemCodex();
	ClearBossBattleRetryRequest(FString(), false);
	CloseDungeonAbandonmentConfirmation(GameplayAbandonmentWidget);
	if (SkillWindowComponent) SkillWindowComponent->CloseWindow();
	CloseProjectionWindow(InventoryProjectionWidget);
	CloseProjectionWindow(EquipmentProjectionWidget);
	CloseProjectionWindow(RewardMailWidget);
	if (InventoryProjectionViewModel)
	{
		InventoryProjectionViewModel->InitializeFromPlayerController(nullptr);
		InventoryProjectionViewModel = nullptr;
	}
	if (auto* Manager = UUIManager::Get(this); Manager->GetPanelState() == WindowInputState)
	{
		Manager->ClearPanelsForController(*this);
	}
	if (QuickSlotComponent) QuickSlotComponent->ReleaseAllSkillInputs();
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (auto* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
			Subsystem && InputConfigDataAsset && InputConfigDataAsset->GetOuter() == this)
		{
			if (SkillQuickSlotInputContext.IsValid()) Subsystem->RemoveMappingContext(SkillQuickSlotInputContext.Get());
			Subsystem->RemoveMappingContext(InputConfigDataAsset->DefaultMappingContext);
		}
	}
	SkillQuickSlotInputContext.Reset();
	if (ObservedBossBattleGameState.IsValid())
	{
		ObservedBossBattleGameState->OnBattleSnapshotChanged.RemoveDynamic(
			this, &ThisClass::HandleBossBattleSnapshotChanged);
	}
	ObservedBossBattleGameState.Reset();
	if (BossMechanicWidget)
	{
		BossMechanicWidget->RemoveFromParent();
		BossMechanicWidget = nullptr;
	}
	if (BossResultWidget)
	{
		BossResultWidget->RemoveFromParent();
		BossResultWidget = nullptr;
	}
	if (DungeonResultActionsWidget)
	{
		DungeonResultActionsWidget->RemoveFromParent();
		DungeonResultActionsWidget = nullptr;
	}
	if (DungeonPartyCombatWidget)
	{
		DungeonPartyCombatWidget->RemoveFromParent();
		DungeonPartyCombatWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ARPGPlayerController::RefreshControlledPawnReferences()
{
	if (PlayerCharacter != GetPawn() && IsInteracting()) EndInteract();
	if (SkillWindowComponent) SkillWindowComponent->CloseWindow();
	if (QuickSlotComponent) QuickSlotComponent->ReleaseAllSkillInputs();
	PlayerCharacter = Cast<ARPGPlayer>(GetPawn());
	QuickSlotComponent = GetPawn() ? GetPawn()->FindComponentByClass<UQuickSlotComponent>() : nullptr;

	if (QuickSlotComponent)
	{
		QuickSlotComponent->BindInventoryProjection(
			FindComponentByClass<URPGInventoryProjectionComponent>());
	}
	if (ItemCommandComponent)
	{
		ItemCommandComponent->HandlePawnChanged();
	}
}

void ARPGPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	InteractionProgress->UpdateInteraction(DeltaSeconds);
	if (IsLocalController())
	{
		UpdateBossBattlePresentation();
		UpdateDungeonPartyCombatPresentation();
	}
}

void ARPGPlayerController::UpdateBossBattlePresentation()
{
	if (!IsLocalController() || !GetWorld())
	{
		return;
	}
	UpdateBossBattleRetryRequest();
	if (BossResultWidget)
		if (UWidget* Retry = BossResultWidget->GetWidgetFromName(TEXT("RetryButton")))
			Retry->SetIsEnabled(CanRequestBossBattleRestart());
	ARPGBossBattleGameState* BattleGameState = GetWorld()->GetGameState<ARPGBossBattleGameState>();
	UpdateBossMechanicPresentation(BattleGameState ? BattleGameState->GetBattleSnapshot() : FRPGBossBattleSnapshot());
	if (ObservedBossBattleGameState.Get() == BattleGameState)
	{
		if (BattleGameState) EnsureDungeonResultActions(BattleGameState->GetBattleSnapshot());
		return;
	}
	if (ObservedBossBattleGameState.IsValid())
	{
		ObservedBossBattleGameState->OnBattleSnapshotChanged.RemoveDynamic(
			this, &ThisClass::HandleBossBattleSnapshotChanged);
	}
	ObservedBossBattleGameState = BattleGameState;
	LastPresentedBossBattleRevision = INDEX_NONE;
	if (BattleGameState)
	{
		BattleGameState->OnBattleSnapshotChanged.AddUniqueDynamic(
			this, &ThisClass::HandleBossBattleSnapshotChanged);
		HandleBossBattleSnapshotChanged(BattleGameState->GetBattleSnapshot());
	}
}

void ARPGPlayerController::UpdateBossMechanicPresentation(const FRPGBossBattleSnapshot& Snapshot)
{
	// The legacy GameMode creates the listen/standalone HUD. Remote clients have no GameMode.
	const bool bNeedsWidget = IsLocalController() && GetNetMode() == NM_Client && GetLocalPlayer() &&
		GetWorld() && !GetWorld()->bIsTearingDown && !IsActorBeingDestroyed() &&
		Snapshot.BattleState == EBossBattleState::InProgress;
	if (!bNeedsWidget)
	{
		if (BossMechanicWidget)
		{
			BossMechanicWidget->RemoveFromParent();
			BossMechanicWidget = nullptr;
		}
		return;
	}
	if (!BossMechanicWidget)
	{
		// Native presentation reads only replicated snapshots; no client GameMode Blueprint calls.
		BossMechanicWidget = CreateWidget<URPGBossBattleInfoWidget>(this, URPGBossBattleInfoWidget::StaticClass());
		if (BossMechanicWidget) BossMechanicWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (BossMechanicWidget && !BossMechanicWidget->IsInViewport())
	{
		BossMechanicWidget->AddToPlayerScreen(10);
	}
}

void ARPGPlayerController::HandleBossBattleSnapshotChanged(const FRPGBossBattleSnapshot& Snapshot)
{
	if (!IsLocalController() || Snapshot.Revision == LastPresentedBossBattleRevision)
	{
		return;
	}
	LastPresentedBossBattleRevision = Snapshot.Revision;
	UpdateBossMechanicPresentation(Snapshot);
	CloseDungeonAbandonmentConfirmation(GameplayAbandonmentWidget);
	ClearBossBattleRetryRequest(FString());
	if (DungeonResultActionsWidget)
	{
		DungeonResultActionsWidget->RemoveFromParent();
		DungeonResultActionsWidget = nullptr;
	}
	if (BossResultWidget)
	{
		BossResultWidget->RemoveFromParent();
		BossResultWidget = nullptr;
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
	const TSoftClassPtr<URPGWidgetBase>* ResultClass = nullptr;
	if (Snapshot.BattleState == EBossBattleState::Victory)
	{
		ResultClass = &BossVictoryWidgetClass;
	}
	else if (Snapshot.BattleState == EBossBattleState::Defeated)
	{
		ResultClass = &BossDefeatWidgetClass;
	}
	if (!ResultClass)
	{
		return;
	}
	const TSubclassOf<URPGWidgetBase> LoadedClass = ResultClass->LoadSynchronous();
	if (!LoadedClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("Boss result widget class is unavailable on this client."));
		return;
	}
	BossResultWidget = CreateWidget<URPGWidgetBase>(this, LoadedClass);
	if (BossResultWidget)
	{
		if (Snapshot.BattleState == EBossBattleState::Defeated)
		{
			if (!RPGBossBattleUI::BindRetryButton(
				BossResultWidget->GetWidgetFromName(TEXT("RetryButton")), this))
			{
				UE_LOG(LogTemp, Warning, TEXT("Boss defeat widget has no supported RetryButton click event."));
			}
		}
		BossResultWidget->AddToViewport(100);
		EnsureDungeonResultActions(Snapshot);
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(DungeonResultActionsWidget
			? DungeonResultActionsWidget->TakeWidget() : BossResultWidget->TakeWidget());
		SetInputMode(InputMode);
		SetShowMouseCursor(true);
	}
}

void ARPGPlayerController::EnsureDungeonResultActions(const FRPGBossBattleSnapshot& Snapshot)
{
	if (!IsLocalController() || !BossResultWidget || DungeonResultActionsWidget
		|| (Snapshot.BattleState != EBossBattleState::Victory && Snapshot.BattleState != EBossBattleState::Defeated)) return;
	URPGDungeonSessionSubsystem* Flow = GetGameInstance()
		? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	// Offline retry/exit behavior remains unchanged. Late-arriving client flow/identity
	// can attach the online controls without needing a new battle snapshot revision.
	if (!Flow || Flow->GetSelectedCharacterId().IsEmpty()
		|| Flow->GetCurrentDungeonSession().DungeonSessionId.IsEmpty()) return;
	DungeonResultActionsWidget = CreateWidget<URPGDungeonResultActionsWidget>(this,
		URPGDungeonResultActionsWidget::StaticClass());
	if (!DungeonResultActionsWidget) return;
	DungeonResultActionsWidget->InitializeResult(Snapshot.BattleState == EBossBattleState::Victory);
	DungeonResultActionsWidget->SetIsFocusable(true);
	DungeonResultActionsWidget->AddToViewport(110);
	if (UWidget* Exit = BossResultWidget->GetWidgetFromName(TEXT("ExitButton")))
	{
		if (!RPGBossBattleUI::BindReturnButton(Exit, this))
		{
			Exit->SetIsEnabled(false); // An unsupported legacy click must not bypass settlement.
			UE_LOG(LogTemp, Warning, TEXT("Boss result ExitButton has no supported return dispatcher."));
		}
	}
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(DungeonResultActionsWidget->TakeWidget());
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
}

void ARPGPlayerController::RequestDungeonReturnFromResult()
{
	const ARPGPlayerState* State = GetPlayerState<ARPGPlayerState>();
	const URPGDungeonSessionSubsystem* Flow = GetGameInstance()
		? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	if (IsLocalController() && State && Flow && State->HasAuthenticatedCharacter()
		&& State->GetBackendCharacterId().Equals(Flow->GetSelectedCharacterId(), ESearchCase::CaseSensitive)
		&& State->GetBackendDungeonSessionId().Equals(Flow->GetCurrentDungeonSession().DungeonSessionId, ESearchCase::CaseSensitive))
	{
		// A legacy exit click still performs an authenticated fresh backend read;
		// Pending/InProgress cannot schedule a local OpenLevel.
		RequestDungeonReturnToLobby();
	}
}

void ARPGPlayerController::RequestBossBattleRestart()
{
	TryRequestBossBattleRestart();
}

bool ARPGPlayerController::IsBossBattleRestartPending() const
{
	return PendingBossBattleRetryId != 0 && PendingBossBattleRetryWorld.Get() == GetWorld();
}

bool ARPGPlayerController::CanRequestBossBattleRestart() const
{
	const UWorld* World = GetWorld();
	if (!IsLocalController() || !World || World->bIsTearingDown || IsBossBattleRestartPending()
		|| IsDungeonGameplayRevoked(this) || IsDungeonGameplayRevoked(GetPawn())) return false;
	const auto* Battle = World->GetGameState<ARPGBossBattleGameState>();
	if (!Battle) return false;
	const EBossBattleState State = Battle->GetBattleSnapshot().BattleState;
	if (State != EBossBattleState::Defeated && State != EBossBattleState::Victory) return false;
	const UGameInstance* Instance = GetGameInstance();
	const auto* Flow = Instance ? Instance->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	const auto* Web = Instance ? Instance->GetSubsystem<UHttpWebManager>() : nullptr;
	const auto* Authentication = Instance ? Instance->GetSubsystem<URPGSteamAuthSubsystem>() : nullptr;
	const auto* AuthenticatedState = GetPlayerState<ARPGPlayerState>();
	// Direct-IP/offline multiplayer is not a persistent dungeon merely because it is a client.
	const bool bPersistent = (Web && Web->IsConfiguredForDungeonServer()) || (World->GetNetMode() == NM_Client
		&& ((AuthenticatedState && AuthenticatedState->HasAuthenticatedCharacter()) || (Flow && !Flow->GetCurrentDungeonSession().DungeonSessionId.IsEmpty())));
	if (!bPersistent) return true;
	if (State != EBossBattleState::Defeated || !Flow || !Web || !Web->HasAccessToken()
		|| !AuthenticatedState || !AuthenticatedState->HasAuthenticatedCharacter() || Flow->IsRequestInFlight()
		|| (Authentication && Authentication->IsLoginRequestInFlight())
		|| Flow->HasUnresolvedDungeonAbandonment()
		|| Flow->GetFlowState() == ERPGDungeonClientFlowState::ReturningToLobby
		|| !Web->GetAuthenticatedSteamId().Equals(AuthenticatedState->GetAuthenticatedSteamId(), ESearchCase::CaseSensitive)) return false;
	const FRPGDungeonSession Session = Flow->GetCurrentDungeonSession();
	const FRPGDungeonRewardDeliveryNotice Notice = AuthenticatedState->GetRewardDeliveryNotice();
	return !Session.DungeonSessionId.IsEmpty() && Session.State.Equals(TEXT("InProgress"), ESearchCase::CaseSensitive)
		&& Flow->GetSelectedCharacterId().Equals(AuthenticatedState->GetBackendCharacterId(), ESearchCase::CaseSensitive)
		&& Session.DungeonSessionId.Equals(AuthenticatedState->GetBackendDungeonSessionId(), ESearchCase::CaseSensitive)
		&& Session.Members.ContainsByPredicate([&](const FRPGDungeonSessionMember& Member)
			{ return Member.CharacterId.Equals(AuthenticatedState->GetBackendCharacterId(), ESearchCase::CaseSensitive); })
		&& !(Notice.bApplied && Notice.DungeonSessionId.Equals(Session.DungeonSessionId, ESearchCase::CaseSensitive));
}

bool ARPGPlayerController::TryRequestBossBattleRestart()
{
	UpdateBossBattleRetryRequest();
	if (!CanRequestBossBattleRestart()) return false;
	if (++BossBattleRetrySerial == 0) ++BossBattleRetrySerial;
	const uint32 RequestId = BossBattleRetrySerial;
	PendingBossBattleRetryId = RequestId;
	PendingBossBattleRetryRevision = GetWorld()->GetGameState<ARPGBossBattleGameState>()->GetBattleSnapshot().Revision;
	PendingBossBattleRetryWorld = GetWorld();
	BossBattleRetryDeadline = FPlatformTime::Seconds() + 10.0;
	BossBattleRestartError.Reset();
	OnBossBattleRetryRequestChanged.Broadcast();
	ServerRequestBossBattleRestart(RequestId, PendingBossBattleRetryRevision);
	return true;
}

void ARPGPlayerController::ClearBossBattleRetryRequest(const FString& ErrorCode, const bool bNotify)
{
	const bool bChanged = PendingBossBattleRetryId != 0 || BossBattleRestartError != ErrorCode;
	PendingBossBattleRetryId = 0;
	PendingBossBattleRetryRevision = INDEX_NONE;
	PendingBossBattleRetryWorld.Reset();
	BossBattleRetryDeadline = 0.0;
	BossBattleRestartError = ErrorCode;
	if (bNotify && bChanged) OnBossBattleRetryRequestChanged.Broadcast();
}

void ARPGPlayerController::UpdateBossBattleRetryRequest()
{
	if (PendingBossBattleRetryId == 0) return;
	const auto* Battle = GetWorld() ? GetWorld()->GetGameState<ARPGBossBattleGameState>() : nullptr;
	if (PendingBossBattleRetryWorld.Get() != GetWorld() || !Battle
		|| Battle->GetBattleSnapshot().Revision != PendingBossBattleRetryRevision)
		ClearBossBattleRetryRequest(FString());
	else if (FPlatformTime::Seconds() >= BossBattleRetryDeadline)
		ClearBossBattleRetryRequest(TEXT("boss_retry_timed_out"));
}

void ARPGPlayerController::ServerRequestBossBattleRestart_Implementation(const uint32 RequestId, const int32 ExpectedBattleRevision)
{
	bool bAccepted = false;
	const double Now = FPlatformTime::Seconds();
	if (RequestId != 0 && ExpectedBattleRevision >= 0 && Now >= NextServerBossBattleRetryTime)
	{
		NextServerBossBattleRetryTime = Now + 1.0;
		if (auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARPGBossBattleGameMode>() : nullptr)
			bAccepted = Mode->TryRestartBattleForParticipant(this, ExpectedBattleRevision);
	}
	ClientBossBattleRestartResult(RequestId, bAccepted);
}

void ARPGPlayerController::ClientBossBattleRestartResult_Implementation(const uint32 RequestId, const bool bAccepted)
{
	if (!IsLocalController() || !IsBossBattleRestartPending() || RequestId != PendingBossBattleRetryId) return;
	// Acceptance is not a local battle transition: retain the lock until the new server snapshot arrives.
	if (!bAccepted) ClearBossBattleRetryRequest(TEXT("boss_retry_rejected"));
}

bool ARPGPlayerController::RequestDungeonReturnToLobby()
{
	UGameInstance* GameInstance = GetGameInstance();
	URPGDungeonSessionSubsystem* DungeonFlow = GameInstance
		? GameInstance->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	return IsLocalController() && DungeonFlow && DungeonFlow->ReturnToLobby(this);
}

void ARPGPlayerController::ServerRequestDungeonLobbyDisconnect_Implementation()
{
	if (UWorld* World = GetWorld())
		if (ARPGGameModeBase* Mode = World->GetAuthGameMode<ARPGGameModeBase>())
			Mode->RequestPlannedDungeonLobbyDisconnect(this);
}

// --- 핸들러 구현부 (이름 규칙: Input_태그명) ---

void ARPGPlayerController::StartWeaponJump()
{
	auto* JumpingPawn = Cast<ARPGPlayer>(GetPawn());
	if (!JumpingPawn || !IsLocalController() || IsMoveInputIgnored() || WindowInputState->HasOpenWindows()
		|| ContentEntryPopup || GameplayAbandonmentWidget || (HUD && (HUD->bIsMenuVisible || HUD->bIsOptionMenuVisible))
		|| IsDungeonGameplayRevoked(JumpingPawn) || !JumpingPawn->CanJump()) return;
	const auto* Loadout = JumpingPawn->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	const auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
	const auto* Context = IsValid(Weapon) ? Weapon->PlayerWeaponData.WeaponInputMappingContext.Get() : nullptr;
	if (!Context || !BoundWeaponJumpAction || !Context->GetMappings().ContainsByPredicate(
		[this](const auto& Mapping) { return Mapping.Action == BoundWeaponJumpAction; })) return;
	JumpInputPawn = JumpingPawn;
	JumpingPawn->Jump();
}

void ARPGPlayerController::ReleaseWeaponJump()
{
	if (auto* JumpingPawn = JumpInputPawn.Get()) JumpingPawn->StopJumping();
	JumpInputPawn.Reset();
}

void ARPGPlayerController::Input_Move(const FInputActionValue& InputActionValue)
{
	if (PlayerCharacter) PlayerCharacter->Move(InputActionValue);
}

void ARPGPlayerController::Input_Look(const FInputActionValue& InputActionValue)
{
	if (PlayerCharacter) PlayerCharacter->Look(InputActionValue);
}

void ARPGPlayerController::Input_CameraZoom(const FInputActionValue& InputActionValue)
{
	if (WindowInputState->HasOpenWindows()) return;
	if (PlayerCharacter && bCanZoom)
	{		
		PlayerCharacter->HandleCameraZoom(InputActionValue);
		bCanZoom = false;
		GetWorld()->GetTimerManager().SetTimer(ZoomDelayHandle, this, &ThisClass::EnableCameraZoom, 0.5f, false);
	}
}

void ARPGPlayerController::Input_SwitchTarget(const FInputActionValue& InputActionValue)
{
	if (WindowInputState->HasOpenWindows()) return;
	// Triggered와 Completed를 모두 처리할 수 있음
	if (InputActionValue.Get<FVector2D>() != FVector2D::ZeroVector)
	{
		SwitchDirection = InputActionValue.Get<FVector2D>();
	}
	else // Completed 시점 (Value가 0이 됨)
	{
		FGameplayEventData Data;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(PlayerCharacter,
			SwitchDirection.X > 0.f ? RPGGameplayTags::Player_Event_SwitchTarget_Right : RPGGameplayTags::Player_Event_SwitchTarget_Left, Data);
	}
}

void ARPGPlayerController::Input_PickUp_Items(const FInputActionValue& InputActionValue)
{
	if (InputActionValue.Get<bool>()) BeginInteract();
}

void ARPGPlayerController::Input_ToggleMenu(const FInputActionValue& Value)
{
	if (CloseTopPlayerWindow()) return;
	if (ShowDungeonAbandonmentConfirmation()) return;
	if (HUD) HUD->ToggleMenu();
}

bool ARPGPlayerController::ShowDungeonAbandonmentConfirmation()
{
	const auto* Flow = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	if (!IsLocalController() || IsActorBeingDestroyed() || !GetLocalPlayer() || !GetWorld() || GetWorld()->bIsTearingDown
		|| !Flow || !Flow->CanQueueDungeonAbandonmentFromGameplay(this)) return false;
	if (GameplayAbandonmentWidget) { WindowInputState->FocusWindow(*GameplayAbandonmentWidget); return true; }
	TStrongObjectPtr<URPGDungeonResultActionsWidget> Widget(CreateWidget<URPGDungeonResultActionsWidget>(this));
	if (!Widget.IsValid()) return false;
	Widget->InitializeGameplayAbandonment();
	Widget->SetIsFocusable(true);
	GameplayAbandonmentWidget = Widget.Get();
	if (!UUIManager::Get(this)->OpenPanel(*Widget, 120,
		FSimpleDelegate::CreateUObject(this, &ThisClass::CloseDungeonAbandonmentConfirmation, Widget.Get()),
		ERPGPanelInput::Modal, true))
	{
		CloseDungeonAbandonmentConfirmation(Widget.Get());
		return false;
	}
	// Window/focus delegates may synchronously tear down this controller or open
	// a replacement. Never attach the old widget or clear the replacement's input.
	if (GameplayAbandonmentWidget != Widget.Get() || IsActorBeingDestroyed() || !GetWorld() || GetWorld()->bIsTearingDown
		|| !IsValid(Flow) || !Flow->CanQueueDungeonAbandonmentFromGameplay(this)
		|| !Widget->IsInViewport() || GameplayAbandonmentWidget != Widget.Get()
		|| !Widget->OpenGameplayAbandonmentConfirmation())
	{
		CloseDungeonAbandonmentConfirmation(Widget.Get());
		return false;
	}
	WindowInputState->FocusWindow(*Widget);
	return GameplayAbandonmentWidget == Widget.Get();
}

void ARPGPlayerController::CloseDungeonAbandonmentConfirmation(URPGDungeonResultActionsWidget* ExpectedWidget)
{
	if (!ExpectedWidget || GameplayAbandonmentWidget != ExpectedWidget) return;
	TStrongObjectPtr<URPGDungeonResultActionsWidget> KeepAlive(ExpectedWidget);
	GameplayAbandonmentWidget = nullptr;
	WindowInputState->EndWindow(*ExpectedWidget);
	ExpectedWidget->RemoveFromParent();
}

void ARPGPlayerController::Input_ShowEquipmentWidget(const FInputActionValue& Value)
{
	ToggleInventory();
}

bool ARPGPlayerController::ToggleQuestJournal()
{
    if (!IsLocalController() || bItemPresentationEnded || ContentEntryPopup || GameplayAbandonmentWidget
        || (HUD && (HUD->bIsMenuVisible || HUD->bIsOptionMenuVisible))) return false;
    if (const auto* Input = Cast<UEnhancedPlayerInput>(PlayerInput))
        for (const auto& Mapping : Input->GetEnhancedActionMappingsView())
            if (Mapping.Key == EKeys::J) return false;
    return URPGQuestJournal::Toggle(this);
}

bool ARPGPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    // Gameplay delivery can bypass the Slate preprocessor after travel.
    if (Params.Event == IE_Pressed && Params.Key == EKeys::J && FSlateApplication::IsInitialized()
        && !FSlateApplication::Get().GetModifierKeys().AnyModifiersDown() && ToggleQuestJournal()) return true;
	// A held pawn may have its normal ability input suspended. Resolve the
	// live dodge binding at the controller before dispatching gameplay input.
	if (Params.Event == IE_Pressed && IsLocalController() && GetPawn() && !WindowInputState->HasOpenWindows())
	{
		auto* Hold = GetPawn()->FindComponentByClass<URPGBossGrabHold>();
		if (Hold && Hold->IsHeld() && Params.Key == GetCurrentKeyForTag(RPGGameplayTags::InputTag_Roll))
		{
			Hold->RequestResist();
			return true;
		}
	}
	return Super::InputKey(Params);
}

void ARPGPlayerController::Input_AbilityInputPressed(FGameplayTag InInputTag)
{
	if (WindowInputState->HasOpenWindows()) return;
	if (InInputTag == RPGGameplayTags::InputTag_Roll && GetPawn())
		if (auto* Hold = GetPawn()->FindComponentByClass<URPGBossGrabHold>(); Hold && Hold->IsHeld())
		{
			Hold->RequestResist();
			return;
		}
	if (InInputTag == RPGGameplayTags::InputTag_MustBeHeld_Block)
	{
		// The old action is now an edge-triggered universal defense, not a held GAS block.
		if (!IsMoveInputIgnored() && !ContentEntryPopup && !GameplayAbandonmentWidget
			&& !(HUD && (HUD->bIsMenuVisible || HUD->bIsOptionMenuVisible)))
			if (auto* Guard = GetPawn() ? GetPawn()->FindComponentByClass<URPGJustGuardComponent>() : nullptr)
				Guard->RequestJustGuard();
		return;
	}
	if (FRPGQuickSlotInputBindings::OwnsAbilityInput(InputConfigDataAsset, InInputTag)) return;
	if (QuickSlotComponent && QuickSlotComponent->GetActionBarContext()->PressTag(InInputTag)) return;
	if (PlayerCharacter) PlayerCharacter->GetRPGAbilitySystemComponent()->OnAbilityInputPressed(InInputTag);
}

void ARPGPlayerController::Input_AbilityInputReleased(FGameplayTag InInputTag)
{
	if (InInputTag == RPGGameplayTags::InputTag_MustBeHeld_Block) return;
	if (FRPGQuickSlotInputBindings::OwnsAbilityInput(InputConfigDataAsset, InInputTag)) return;
	if (QuickSlotComponent) QuickSlotComponent->GetActionBarContext()->ReleaseTag(InInputTag);
	if (PlayerCharacter) PlayerCharacter->GetRPGAbilitySystemComponent()->OnAbilityInputReleased(InInputTag);
}

void ARPGPlayerController::ToggleInventory()
{
	ToggleInventoryProjection();
}

void ARPGPlayerController::ToggleSkillWindow()
{
	if (SkillWindowComponent) SkillWindowComponent->ToggleWindow();
}

URPGWidgetBase* ARPGPlayerController::FindItemCodex() const
{
	return Cast<URPGWidgetBase>(WindowInputState->FindWindow(RPGItemCodex::IsWindow));
}

void ARPGPlayerController::OpenItemCodex()
{
	const auto* PlayerHUD = Cast<ARPGHUD>(GetHUD());
	if (!IsLocalController() || !GetLocalPlayer() || !GetPawn() || bItemPresentationEnded
		|| IsActorBeingDestroyed() || !GetWorld() || GetWorld()->bIsTearingDown || ContentEntryPopup || GameplayAbandonmentWidget
		|| !PlayerHUD || !PlayerHUD->GetPlayerHUDWidget() || PlayerHUD->bIsMenuVisible || PlayerHUD->bIsOptionMenuVisible
		|| FindItemCodex())
	{
		return;
	}

	TSharedPtr<SWidget> Search;
	TStrongObjectPtr<URPGWidgetBase> Widget(RPGItemCodex::CreateWindow(*this,
		FSimpleDelegate::CreateUObject(this, &ThisClass::CloseItemCodex), Search));
	if (Widget.IsValid() && AttachPlayerModal(*Widget, 130))
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Search).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		if (FSlateApplication::IsInitialized() && Search.IsValid())
		{
			const int32 UserIndex = FSlateApplication::Get().GetUserIndexForController(GetLocalPlayer()->GetControllerId());
			FSlateApplication::Get().SetUserFocus(UserIndex, Search, EFocusCause::SetDirectly);
		}
	}
}

void ARPGPlayerController::CloseItemCodex()
{
	if (URPGWidgetBase* Widget = FindItemCodex())
	{
		ClosePlayerModal(*Widget);
	}
}

void ARPGPlayerController::ShowContentEntry(TSubclassOf<URPGContentEntryWidget> WidgetClass)
{
	if (!WidgetClass || bItemPresentationEnded || !GetLocalPlayer() || IsActorBeingDestroyed()
		|| !GetWorld() || GetWorld()->bIsTearingDown || GameplayAbandonmentWidget) return;
	if (ContentEntryPopup)
	{
		WindowInputState->FocusWindow(*ContentEntryPopup);
		return;
	}
	if (ContentEntryConfirmation) return;
	ContentEntryPopup = CreateWidget<URPGContentEntryWidget>(this, WidgetClass);
	if (ContentEntryPopup) AttachPlayerModal(*ContentEntryPopup, 140);
}

bool ARPGPlayerController::ShowContentEntryConfirmation(URPGContentEntryWidget& Entry,
	TSubclassOf<URPGMessageBox> WidgetClass, FGameplayTag LevelTag)
{
	if (ContentEntryPopup != &Entry || !WidgetClass || bItemPresentationEnded || !Entry.IsInViewport()) return false;
	if (ContentEntryConfirmation)
	{
		WindowInputState->FocusWindow(*ContentEntryConfirmation);
		return true;
	}
	ContentEntryConfirmation = CreateWidget<URPGMessageBox>(this, WidgetClass);
	if (!ContentEntryConfirmation) return false;
	ContentEntryConfirmation->SetGameLevelTag(LevelTag);
	return AttachPlayerModal(*ContentEntryConfirmation, 141);
}

bool ARPGPlayerController::AttachPlayerModal(URPGWidgetBase& Widget, const int32 Layer)
{
	UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get();
	const TStrongObjectPtr<URPGWidgetBase> KeepAlive(&Widget);
	Widget.SetIsFocusable(true);
	Widget.SetVisibility(ESlateVisibility::Visible);
	UWorld* World = GetWorld();
	if (Viewport && World && World->GetGameViewport()
		&& (ContentEntryPopup == &Widget || ContentEntryConfirmation == &Widget || RPGItemCodex::IsWindow(Widget)))
	{
		if (!Viewport->OnWidgetRemoved.IsBoundToObject(this))
			Viewport->OnWidgetRemoved.AddUObject(this, &ThisClass::OnPlayerModalRemoved);
		if (UUIManager::Get(this)->OpenPanel(Widget, Layer,
			FSimpleDelegate::CreateWeakLambda(this, [this, Panel = TWeakObjectPtr<URPGWidgetBase>(&Widget)]
			{
				if (auto* Current = Panel.Get()) ClosePlayerModal(*Current);
			}), ERPGPanelInput::Modal))
		{
			return true;
		}
	}
	ClosePlayerModal(Widget);
	return false;
}

void ARPGPlayerController::ClosePlayerModal(URPGWidgetBase& Widget)
{
	const TStrongObjectPtr<URPGWidgetBase> KeepAlive(&Widget);
	Widget.RemoveFromParent();
	OnPlayerModalRemoved(&Widget);
}

void ARPGPlayerController::OnPlayerModalRemoved(UWidget* Widget)
{
	if (!Widget) return;
	if (Widget == ContentEntryPopup)
	{
		ContentEntryPopup = nullptr;
	}
	else if (Widget == ContentEntryConfirmation)
	{
		ContentEntryConfirmation = nullptr;
	}
	else if (const auto* Codex = Cast<UUserWidget>(Widget); !Codex || !RPGItemCodex::IsWindow(*Codex)) return;
	WindowInputState->EndWindow(*CastChecked<URPGWidgetBase>(Widget));
	if (!ContentEntryPopup && ContentEntryConfirmation) ClosePlayerModal(*ContentEntryConfirmation);
	if (!ContentEntryPopup && !ContentEntryConfirmation && !FindItemCodex())
	{
		if (auto* Viewport = UGameViewportSubsystem::Get()) Viewport->OnWidgetRemoved.RemoveAll(this);
	}
}

bool ARPGPlayerController::HandlePlayerWindowKeyDown(UUserWidget* SourceWindow, const FKeyEvent& Event)
{
	if (!SourceWindow || !WindowInputState->ContainsWindow(*SourceWindow)) return false;
	if (ContentEntryPopup)
	{
		if (Event.GetKey() == EKeys::Escape)
		{
			if (!Event.IsRepeat()) CloseTopPlayerWindow();
			return true;
		}
		return SourceWindow != ContentEntryPopup && SourceWindow != ContentEntryConfirmation;
	}
	if (!IsProjectionWindow(SourceWindow)
		&& (!SkillWindowComponent || SourceWindow != SkillWindowComponent->GetWindow())) return false;
	const FKey Key = Event.GetKey();
	const bool bEquipmentToggle = Key == EKeys::P;
	const bool bSkillToggle = SkillWindowComponent && SkillWindowComponent->GetToggleKeys().Contains(Key);
	bool bInventoryToggle = false;
	if (const UInputAction* Action = InputConfigDataAsset
		? InputConfigDataAsset->FindNativeInputActionByTag(RPGGameplayTags::InputTag_ShowEquipmentWidget) : nullptr)
	{
		const UEnhancedInputLocalPlayerSubsystem* Subsystem = GetLocalPlayer()
			? GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		bInventoryToggle = Subsystem && Subsystem->QueryKeysMappedToAction(Action).Contains(Key);
	}
	if (!bSkillToggle && !bInventoryToggle && !bEquipmentToggle && Key != EKeys::Escape) return false;
	// A routed event is consumed so Enhanced Input cannot toggle it a second time.
	if (Event.IsRepeat()) return true;
	if (GameplayAbandonmentWidget) return true;
	if (bEquipmentToggle) ToggleEquipmentProjection();
	else if (bSkillToggle) ToggleSkillWindow();
	else if (bInventoryToggle) ToggleInventory();
	else CloseTopPlayerWindow();
	return true;
}

URPGInventoryProjectionViewModel* ARPGPlayerController::GetInventoryProjectionViewModel()
{
	if (bItemPresentationEnded || !IsLocalController()) return nullptr;
	if (!InventoryProjectionViewModel)
		InventoryProjectionViewModel = NewObject<URPGInventoryProjectionViewModel>(this);
	if (!InventoryProjectionViewModel->IsBoundToPlayerController(this))
		InventoryProjectionViewModel->InitializeFromPlayerController(this);
	return InventoryProjectionViewModel;
}

bool ARPGPlayerController::TryConsumeInventoryItem(const FGuid ItemId, FGuid& OutRequestId)
{
	OutRequestId.Invalidate();
	URPGInventoryProjectionViewModel* Model = GetInventoryProjectionViewModel();
	return Model && Model->RequestConsume(ItemId, OutRequestId);
}

bool ARPGPlayerController::EnsureInventoryProjectionWidget(const bool bEquipment)
{
	if (bItemPresentationEnded || !IsLocalController()) return false;
	TObjectPtr<URPGInventoryProjectionWidget>& Widget = bEquipment
		? EquipmentProjectionWidget
		: InventoryProjectionWidget;
	if (Widget)
	{
		return true;
	}
	const TSubclassOf<URPGInventoryProjectionWidget> WidgetClass =
		(bEquipment
			? EquipmentProjectionWidgetClass
			: InventoryProjectionWidgetClass).LoadSynchronous();
	if (!WidgetClass)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Missing %s projection widget class."),
			bEquipment ? TEXT("equipment") : TEXT("inventory"));
		return false;
	}

	Widget =
		CreateWidget<URPGInventoryProjectionWidget>(
			this,
			WidgetClass);
	if (!Widget)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("Could not create %s projection widget."),
			bEquipment ? TEXT("equipment") : TEXT("inventory"));
		return false;
	}

	Widget->SetVisibility(ESlateVisibility::Collapsed);
	return true;
}

void ARPGPlayerController::DisplayInventoryProjection(
	URPGInventoryProjectionWidget* Widget)
{
	if (!Widget || !IsProjectionWindow(Widget) || bItemPresentationEnded || !IsLocalController()
		|| Widget->IsRemovingFromParent()) return;
	if (WindowInputState->ContainsWindow(*Widget))
	{
		WindowInputState->FocusWindow(*Widget);
		return;
	}

	const TStrongObjectPtr<URPGInventoryProjectionWidget> KeepAlive(Widget);
	Widget->OnWindowClosed.RemoveAll(this);
	Widget->OnWindowClosed.AddUObject(this, &ThisClass::HandleProjectionWindowClosed, Widget);
	Widget->OnWindowInteraction.RemoveAll(this);
	Widget->OnWindowInteraction.AddUObject(this, &ThisClass::RaiseProjectionWindow, Widget);
	Widget->SetIsFocusable(true);
	if (!UUIManager::Get(this)->OpenPanel(*Widget, 20,
		FSimpleDelegate::CreateUObject(this, &ThisClass::CloseProjectionWindow, Widget)))
	{
		Widget->OnWindowClosed.RemoveAll(this);
		Widget->OnWindowInteraction.RemoveAll(this);
		return;
	}
	if (bItemPresentationEnded || !WindowInputState->ContainsWindow(*Widget)) return;
	Widget->SetVisibility(ESlateVisibility::Visible);
	Widget->ActivateWidget();
	if (!bItemPresentationEnded && WindowInputState->ContainsWindow(*Widget) && Widget->IsActivated())
	{
		RPGWindowPlacement::Apply(*Widget, Widget == EquipmentProjectionWidget
			? ERPGWindowSide::Left : Widget == RewardMailWidget ? ERPGWindowSide::Center : ERPGWindowSide::Right);
		WindowInputState->FocusWindow(*Widget);
	}
}

bool ARPGPlayerController::IsProjectionWindow(const UUserWidget* Widget) const
{
	return Widget && (Widget == InventoryProjectionWidget || Widget == EquipmentProjectionWidget || Widget == RewardMailWidget);
}

void ARPGPlayerController::RaiseProjectionWindow(URPGInventoryProjectionWidget* Widget)
{
	if (!bItemPresentationEnded && Widget && Widget->IsActivated()) WindowInputState->RaiseWindow(*Widget);
}

void ARPGPlayerController::CloseProjectionWindow(URPGInventoryProjectionWidget* Widget)
{
	if (!Widget || !WindowInputState->ContainsWindow(*Widget)) return;
	const TStrongObjectPtr<URPGInventoryProjectionWidget> KeepAlive(Widget);
	Widget->OnWindowClosed.RemoveAll(this);
	Widget->OnWindowInteraction.RemoveAll(this);
	Widget->SetVisibility(ESlateVisibility::Collapsed);
	Widget->DeactivateWidget();
	// End last: focus callbacks may reopen a window. Never overwrite that state.
	WindowInputState->EndWindow(*Widget);
}

bool ARPGPlayerController::CloseTopPlayerWindow()
{
	return WindowInputState->RequestCloseTopWindow();
}

void ARPGPlayerController::HandleProjectionWindowClosed(URPGInventoryProjectionWidget* Widget)
{
	CloseProjectionWindow(Widget);
}

bool ARPGPlayerController::ToggleInventoryProjection()
{
	if (bItemPresentationEnded || GameplayAbandonmentWidget) return false;
	if (InventoryProjectionWidget && WindowInputState->ContainsWindow(*InventoryProjectionWidget))
	{
		CloseProjectionWindow(InventoryProjectionWidget);
		return true;
	}
	if (!EnsureInventoryProjectionWidget(false))
	{
		return false;
	}

	DisplayInventoryProjection(InventoryProjectionWidget);
	return true;
}

void ARPGPlayerController::ShowInventoryProjection()
{
	if (EnsureInventoryProjectionWidget(false))
	{
		DisplayInventoryProjection(InventoryProjectionWidget);
	}
}

void ARPGPlayerController::ShowEquipmentProjection()
{
	if (EnsureInventoryProjectionWidget(true))
	{
		DisplayInventoryProjection(EquipmentProjectionWidget);
	}
}

void ARPGPlayerController::ToggleEquipmentProjection()
{
	if (bItemPresentationEnded || GameplayAbandonmentWidget) return;
	if (EquipmentProjectionWidget && WindowInputState->ContainsWindow(*EquipmentProjectionWidget))
	{
		CloseProjectionWindow(EquipmentProjectionWidget);
		return;
	}
	ShowEquipmentProjection();
}

void ARPGPlayerController::ShowRewardMail()
{
	if (bItemPresentationEnded || !IsLocalController())
	{
		return;
	}
	if (!RewardMailWidget)
	{
		TSubclassOf<URPGRewardMailWidget> WidgetClass = RewardMailWidgetClass.IsNull()
			? URPGRewardMailWidget::StaticClass() : RewardMailWidgetClass.LoadSynchronous();
		if (!WidgetClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("Reward mail presentation asset is unavailable; using the native layout."));
			WidgetClass = URPGRewardMailWidget::StaticClass();
		}
		RewardMailWidget = CreateWidget<URPGRewardMailWidget>(this, WidgetClass);
		if (!RewardMailWidget)
		{
			return;
		}
		RewardMailWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	DisplayInventoryProjection(RewardMailWidget);
}

void ARPGPlayerController::ToggleOptionMenu()
{
	if (HUD) HUD->ToggleOptionMenu();
}

void ARPGPlayerController::ShowEquipmentWidget()
{
}
