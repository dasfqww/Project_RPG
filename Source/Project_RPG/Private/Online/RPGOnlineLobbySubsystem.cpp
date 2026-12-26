#include "Online/RPGOnlineLobbySubsystem.h"
#include "UObject/Package.h"
#include "Misc/PackageName.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "GameFramework/Pawn.h"
#include "Component/RPGInventoryProjectionComponent.h"
#include "Controller/RPGPlayerController.h"
#include "UI/MVVM/RPGInventoryProjectionViewModel.h"
#include "RegionTravel/RPGRegionTravelComponent.h"
#include "Progression/RPGEquipmentMutationSubsystem.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Manager/HttpWebManager.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Online/RPGServiceStatusSubsystem.h"
#include "Online/RPGSteamAuthSubsystem.h"
#include "Online/RPGSteamLobbySubsystem.h"
#include "Trading/RPGTradeSubsystem.h"
#include "Auction/RPGAuctionSubsystem.h"
#include "Riding/RPGRidingCollectionSubsystem.h"
#include "Shop/RPGShopSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "UI/Lobby/RPGOnlineLobbyWidget.h"
#include "UI/Lobby/RPGCharacterCustomizationWidget.h"
#include "UI/Notice/RPGPlayerNoticeWidget.h"

namespace
{
	bool HasBlockingLocalTransaction(const APlayerController* Controller)
	{
		ULocalPlayer* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
		if (!Player) return false;
		auto* Shop = Player->GetSubsystem<URPGShopSubsystem>();
		auto* Riding = Player->GetSubsystem<URPGRidingCollectionSubsystem>();
		auto* Trades = Player->GetSubsystem<URPGTradeSubsystem>();
		auto* Auctions = Player->GetSubsystem<URPGAuctionSubsystem>();
		return (Shop && Shop->BlocksTransitions()) || (Riding && Riding->BlocksTransitions())
			|| (Trades && Trades->BlocksTransitions()) || (Auctions && Auctions->BlocksTransitions());
	}

	bool HasUnresolvedLogoutSession(const FRPGDungeonSession& Session)
	{
		if (Session.DungeonSessionId.IsEmpty()) return !Session.State.IsEmpty();
		// Unknown nonempty states must not become an account-switch escape hatch.
		return !Session.State.Equals(TEXT("Cleared"), ESearchCase::CaseSensitive)
			&& !Session.State.Equals(TEXT("Failed"), ESearchCase::CaseSensitive)
			&& !Session.State.Equals(TEXT("Closed"), ESearchCase::CaseSensitive);
	}

	bool IsRegionPartyMember(const FRPGDungeonSession& Session, const FString& CharacterId)
	{
		return !Session.DungeonSessionId.IsEmpty() && Session.Members.ContainsByPredicate(
			[&CharacterId](const FRPGDungeonSessionMember& Member)
			{
				return Member.CharacterId.Equals(CharacterId, ESearchCase::CaseSensitive);
			});
	}
}

bool URPGOnlineLobbySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer) && !IsRunningDedicatedServer();
}

void URPGOnlineLobbySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bShuttingDown = false;
	Collection.InitializeDependency<UHttpWebManager>();
	Collection.InitializeDependency<URPGSteamAuthSubsystem>();
	Collection.InitializeDependency<URPGDungeonSessionSubsystem>();
	Collection.InitializeDependency<URPGSteamLobbySubsystem>();
	if (GEngine)
	{
		GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleFrontendTravelFailure);
		GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleRegionAdmissionFailure);
	}
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickLobby), .25f);
}

void URPGOnlineLobbySubsystem::Deinitialize()
{
	bShuttingDown = true;
	OnLogoutCompleted.Clear();
	if (GEngine)
	{
		GEngine->OnTravelFailure().RemoveAll(this);
		GEngine->OnNetworkFailure().RemoveAll(this);
	}
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	if (CustomizationWidget.IsValid()) CustomizationWidget->RemoveFromParent();
	if (LobbyWidget) LobbyWidget->RemoveFromParent();
	LobbyWidget = nullptr;
	Super::Deinitialize();
}

bool URPGOnlineLobbySubsystem::IsLobbyController(const APlayerController* Controller) const
{
	return IsLocalControllerInMap(Controller, LobbyMapPackage) || IsCharacterSelectionController(Controller);
}

bool URPGOnlineLobbySubsystem::IsCharacterSelectionController(const APlayerController* Controller) const
{
	return IsLocalControllerInMap(Controller, CharacterSelectionMapPackage);
}

bool URPGOnlineLobbySubsystem::IsCharacterCustomizationController(const APlayerController* Controller) const
{
	return !CharacterCustomizationMapPackage.IsEmpty()
		&& IsLocalControllerInMap(Controller, CharacterCustomizationMapPackage);
}

bool URPGOnlineLobbySubsystem::IsSeparateGameplayLobbyController(const APlayerController* Controller) const
{
	return !CharacterSelectionMapPackage.IsEmpty() && LobbyMapPackage.StartsWith(TEXT("/Game/"))
		&& IsLocalControllerInMap(Controller, LobbyMapPackage);
}

bool URPGOnlineLobbySubsystem::IsLocalControllerInMap(const APlayerController* Controller, const FString& Package) const
{
	const UWorld* World = Controller ? Controller->GetWorld() : nullptr;
	// PIE duplicates the map package. Normalize only that world type; ordinary
	// game maps still require the exact configured package, including its path.
	const FString MapPackage = World && World->WorldType == EWorldType::PIE
		? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())
		: (World ? World->GetOutermost()->GetName() : FString());
	return !bShuttingDown && Controller && Controller->IsLocalController() && World && World->IsGameWorld()
		&& World->GetGameInstance() == GetGameInstance() && World->GetNetMode() == NM_Standalone
		&& MapPackage.Equals(Package, ESearchCase::CaseSensitive);
}

bool URPGOnlineLobbySubsystem::IsFrontendTravelPending() const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	return World && PendingFrontendTravel.Get() == World;
}

bool URPGOnlineLobbySubsystem::HasFrontendTravelFailed() const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	return World && FailedFrontendTravel.Get() == World;
}

bool URPGOnlineLobbySubsystem::OpenCharacterSelection(APlayerController* Controller)
{
	return (IsSeparateGameplayLobbyController(Controller) || IsCharacterCustomizationController(Controller))
		&& OpenFrontendMap(Controller, CharacterSelectionMapPackage);
}

bool URPGOnlineLobbySubsystem::OpenCharacterCustomization(APlayerController* Controller, const FRPGBackendCharacter& Character)
{
	const auto* Web = GetGameInstance()->GetSubsystem<UHttpWebManager>();
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	FGuid Id;
	if (!IsCharacterSelectionController(Controller) || !LobbyWidget || LobbyWidget->IsFrontendRequestInFlight()
		|| !Web || !Web->HasAccessToken() || Web->GetAuthenticatedSteamId().IsEmpty()
		|| !Flow || Flow->IsRequestInFlight() || Flow->GetSelectedCharacterId() != Character.CharacterId
		|| !FGuid::Parse(Character.CharacterId, Id) || !Id.IsValid()
		|| !OpenFrontendMap(Controller, CharacterCustomizationMapPackage)) return false;
	EditingCharacterId = Id;
	EditingAccount = Web->GetAuthenticatedSteamId();
	EditingName = Character.Name;
	EditingClassId = Character.ClassId;
	return true;
}

void URPGOnlineLobbySubsystem::ShowCharacterCustomization(APlayerController* Controller)
{
	if (IsFrontendTravelPending() || !Controller->GetWorld()->HasBegunPlay()) return;
	if (CustomizationWidget.IsValid() && CustomizationWidget->GetOwningPlayer() == Controller
		&& CustomizationWidget->IsInViewport()) return;
	auto* Widget = CreateWidget<URPGCharacterCustomizationWidget>(Controller);
	if (!Widget) return;
	CustomizationWidget = Widget;
	Widget->SetCharacter(EditingCharacterId, EditingAccount, EditingName, EditingClassId);
	EditingCharacterId.Invalidate();
	EditingAccount.Reset();
	EditingName.Reset();
	EditingClassId.Reset();
	Widget->AddToViewport(120);
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(Widget->TakeWidget());
	Controller->SetInputMode(Input);
	Controller->bShowMouseCursor = true;
}

bool URPGOnlineLobbySubsystem::EnterGameplayLobby(APlayerController* Controller)
{
	const auto* Web = GetGameInstance()->GetSubsystem<UHttpWebManager>();
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	return IsCharacterSelectionController(Controller) && Web && Web->HasAccessToken() && Flow
		&& !Flow->GetSelectedCharacterId().IsEmpty() && !Flow->IsRequestInFlight()
		&& OpenFrontendMap(Controller, LobbyMapPackage);
}

bool URPGOnlineLobbySubsystem::IsRegionController(const APlayerController* Controller) const
{
	const UWorld* World = IsValid(Controller) ? Controller->GetWorld() : nullptr;
	if (bShuttingDown || !World || !World->IsGameWorld() || World->bIsTearingDown
		|| World->GetNetMode() != NM_Client || World->GetGameInstance() != GetGameInstance()
		|| !Controller->IsLocalController() || Controller->IsActorBeingDestroyed()) return false;

	const FString Map = World->WorldType == EWorldType::PIE
		? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : World->GetOutermost()->GetName();
	return Map.Equals(TEXT("/Game/Maps/RegionTravel/L_Town"), ESearchCase::CaseSensitive)
		|| Map.Equals(TEXT("/Game/Maps/RegionTravel/L_PortalField"), ESearchCase::CaseSensitive)
		|| Map.Equals(TEXT("/Game/Maps/L_Bellmarket"), ESearchCase::CaseSensitive)
		|| Map.Equals(TEXT("/Game/Maps/L_Crownward"), ESearchCase::CaseSensitive);
}

bool URPGOnlineLobbySubsystem::AllowsRegionAction(APlayerController* Controller, ERegionAction Action) const
{
	if (!IsRegionController(Controller) || IsFrontendTravelPending()) return false;
	UGameInstance* GI = GetGameInstance();
	UWorld* World = Controller->GetWorld();
	ULocalPlayer* Player = Controller->GetLocalPlayer();
	const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(World) : nullptr;
	if (!GI || GI->GetWorld() != World || !Player || Player->GetPlayerController(World) != Controller
		|| !IsValid(Controller->GetPawn()) || Controller->GetPawn()->GetController() != Controller
		|| !Context || Context->PendingNetGame || !Context->TravelURL.IsEmpty()) return false;
	const UNetDriver* Driver = World->GetNetDriver();
	const UNetConnection* Server = IsValid(Driver) ? Driver->ServerConnection.Get() : nullptr;
	if (!IsValid(Server) || Server->GetConnectionState() != USOCK_Open || Server->PlayerController != Controller) return false;

	// The server confirms a channel seat through its owner-only projection, never a dungeon credential.
	const auto* Inventory = Controller->FindComponentByClass<URPGInventoryProjectionComponent>();
	const auto* Region = Controller->FindComponentByClass<URPGRegionTravelComponent>();
	if (!IsValid(Inventory) || !Inventory->IsRegionProjection() || Inventory->GetLoadState() != ERPGInventoryProjectionLoadState::Ready
		|| !IsValid(Region) || Region->IsClientTravelPending()
		|| (Action != ERegionAction::EnterDungeon && Region->HasDungeonEntryPermit())) return false;
	if (auto* PlayerController = Cast<ARPGPlayerController>(Controller))
	{
		const auto* Model = PlayerController->GetInventoryProjectionViewModel();
		if (Model && (Model->PendingItemCommandCount > 0 || Model->bInventoryRecoveryInFlight)) return false;
		if (Action != ERegionAction::ReturnToLobby && (!Model || Model->bHasInventoryRecovery
			|| Model->bInventoryRecoveryStorageBlocked || Model->bInventoryAuthorityRevoked)) return false;
	}

	const auto* Web = GI->GetSubsystem<UHttpWebManager>();
	const auto* Auth = GI->GetSubsystem<URPGSteamAuthSubsystem>();
	const auto* Flow = GI->GetSubsystem<URPGDungeonSessionSubsystem>();
	const auto* Steam = GI->GetSubsystem<URPGSteamLobbySubsystem>();
	if (!Web || !Web->HasAccessToken() || Web->GetAuthenticatedSteamId().IsEmpty() || Web->IsPlayerProgressionRequestInFlight()
		|| !Auth || Auth->IsLoginRequestInFlight() || !Steam || Steam->IsLobbyRequestInFlight()
		|| !Flow || Flow->GetSelectedCharacterId().IsEmpty() || Flow->IsRequestInFlight()
		|| Flow->GetFlowState() == ERPGDungeonClientFlowState::Connecting || Flow->HasUnresolvedDungeonAbandonment()) return false;

	const bool bRecovery = Flow->HasUnresolvedDeparture() || Flow->HasDepartureRecoveryError();
	if (bRecovery != (Action == ERegionAction::RecoverDeparture)) return false;
	if (Action != ERegionAction::ReturnToLobby
		&& (Steam->IsInPartyLobby() || !Region->IsRegionCharacter(Flow->GetSelectedCharacterId()))) return false;

	const auto* Equipment = GI->GetSubsystem<URPGEquipmentMutationSubsystem>();
	const auto* Narrative = Player->GetSubsystem<URPGNarrativeCoordinator>();
	return !(Equipment && (Equipment->IsRequestInFlight() || Equipment->IsItemsReadInFlight()))
		&& !(Narrative && (Narrative->IsBusy() || Narrative->HasPendingChoice()))
		&& !HasBlockingLocalTransaction(Controller);
}

bool URPGOnlineLobbySubsystem::CanManageRegionParty(APlayerController* Controller) const
{
	return AllowsRegionAction(Controller, ERegionAction::ManageParty);
}

bool URPGOnlineLobbySubsystem::CanRecoverRegionDeparture(APlayerController* Controller) const
{
	return AllowsRegionAction(Controller, ERegionAction::RecoverDeparture);
}

bool URPGOnlineLobbySubsystem::IsRegionAdmissionBlocked() const
{
	const auto* Web = GetGameInstance()->GetSubsystem<UHttpWebManager>();
	const auto* Status = GetGameInstance()->GetSubsystem<URPGServiceStatusSubsystem>();
	return Status && Web && Status->MatchesBackend(Web->GetApiUrl()) && Status->GetState().IsDraining();
}

bool URPGOnlineLobbySubsystem::CanEnterDungeonFromRegion(APlayerController* Controller) const
{
	if (!AllowsRegionAction(Controller, ERegionAction::EnterDungeon) || IsRegionAdmissionBlocked()) return false;
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	const auto Session = Flow->GetCurrentDungeonSession();
	return Flow->GetDungeonAdmissionBlockReason().IsEmpty()
		&& Session.State.Equals(TEXT("InProgress"), ESearchCase::CaseSensitive)
		&& !Session.ServerId.TrimStartAndEnd().IsEmpty() && !Session.ServerAddress.TrimStartAndEnd().IsEmpty()
		&& IsRegionPartyMember(Session, Flow->GetSelectedCharacterId());
}

bool URPGOnlineLobbySubsystem::CanReturnFromRegion(APlayerController* Controller) const
{
	if (!LobbyMapPackage.StartsWith(TEXT("/Game/")) || !AllowsRegionAction(Controller, ERegionAction::ReturnToLobby)) return false;
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	const auto Session = Flow->GetCurrentDungeonSession();
	if (!HasUnresolvedLogoutSession(Session)) return true;
	// A waiting party survives frontend travel. Logout and character changes remain locked.
	const auto* Region = Controller->FindComponentByClass<URPGRegionTravelComponent>();
	return Session.State.Equals(TEXT("Waiting"), ESearchCase::CaseSensitive)
		&& IsValid(Region) && Region->IsRegionCharacter(Flow->GetSelectedCharacterId())
		&& IsRegionPartyMember(Session, Flow->GetSelectedCharacterId());
}

bool URPGOnlineLobbySubsystem::ReturnFromRegion(APlayerController* Controller)
{
	// Leaving the connection releases the seat in server Logout. Keep the account and selected character.
	return CanReturnFromRegion(Controller) && OpenFrontendMap(Controller, LobbyMapPackage);
}

bool URPGOnlineLobbySubsystem::OpenFrontendMap(APlayerController* Controller, const FString& Package)
{
	if (IsFrontendTravelPending()) return false;
	if (!FPackageName::IsValidLongPackageName(Package) || !FPackageName::DoesPackageExist(Package))
	{
		FailedFrontendTravel = Controller->GetWorld();
		return false;
	}
	FailedFrontendTravel.Reset();
	PendingFrontendTravel = Controller->GetWorld();
	UGameplayStatics::OpenLevel(Controller, FName(*Package), true);
	return true;
}

void URPGOnlineLobbySubsystem::HandleFrontendTravelFailure(UWorld* World, ETravelFailure::Type, const FString&)
{
	if (!World || PendingFrontendTravel.Get() != World) return;
	PendingFrontendTravel.Reset();
	EditingCharacterId.Invalidate();
	FailedFrontendTravel = World;
}

void URPGOnlineLobbySubsystem::HandleRegionAdmissionFailure(UWorld* World, UNetDriver* Driver,
	ENetworkFailure::Type FailureType, const FString& Error)
{
	if (!GEngine || !Driver || Driver->NetDriverName != NAME_PendingNetDriver ||
		FailureType != ENetworkFailure::PendingConnectionFailure ||
		(Error != TEXT("town_reservation_required") && Error != TEXT("town_reservation_expired"))) return;

	// Pending connections can fail without a World. Only carry the reason across
	// our own return to the frontend, never the engine error, address or ticket.
	const FWorldContext* Context = GEngine->GetWorldContextFromPendingNetGameNetDriver(Driver);
	if (Context && Context->OwningGameInstance == GetGameInstance() && (!World || Context->World() == World))
		bRegionSeatRejected = true;
}

bool URPGOnlineLobbySubsystem::IsLogoutAllowed(const bool bLocalLobby, const bool bHasCredential,
	const bool bActiveDungeon, const bool bUnresolvedAbandonment, const bool bParty, const bool bBusy)
{
	return bLocalLobby && bHasCredential && !bActiveDungeon && !bUnresolvedAbandonment && !bParty && !bBusy;
}

bool URPGOnlineLobbySubsystem::CanLogoutFromBackend(const APlayerController* Controller) const
{
	if (HasBlockingLocalTransaction(Controller)) return false;
	UGameInstance* GI = GetGameInstance();
	const auto* Web = GI ? GI->GetSubsystem<UHttpWebManager>() : nullptr;
	const auto* Auth = GI ? GI->GetSubsystem<URPGSteamAuthSubsystem>() : nullptr;
	const auto* Flow = GI ? GI->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	const auto* Steam = GI ? GI->GetSubsystem<URPGSteamLobbySubsystem>() : nullptr;
	if (!Web || !Auth || !Flow || !Steam || IsFrontendTravelPending() || Flow->HasUnresolvedDeparture() || Flow->HasDepartureRecoveryError()) return false;
	return IsLogoutAllowed(IsLobbyController(Controller), Web->HasPlayerLogoutCredential(),
		HasUnresolvedLogoutSession(Flow->GetCurrentDungeonSession()), Flow->HasUnresolvedDungeonAbandonment(), Steam->IsInPartyLobby(),
		Auth->IsLoginRequestInFlight() || Flow->IsRequestInFlight() || Steam->IsLobbyRequestInFlight()
		|| Flow->GetFlowState() == ERPGDungeonClientFlowState::Connecting
		|| Flow->GetFlowState() == ERPGDungeonClientFlowState::ReturningToLobby
		|| (LobbyWidget && LobbyWidget->IsFrontendRequestInFlight()));
}

bool URPGOnlineLobbySubsystem::LogoutFromBackend(APlayerController* Controller)
{
	if (!CanLogoutFromBackend(Controller)) return false;
	auto* Web = GetGameInstance()->GetSubsystem<UHttpWebManager>();
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	const FString SteamId = Web->GetAuthenticatedSteamId();
	const FString CharacterId = Flow->GetSelectedCharacterId();
	const FString SessionId = Flow->GetCurrentDungeonSession().DungeonSessionId;
	const TWeakObjectPtr<ThisClass> WeakThis(this);
	const TWeakObjectPtr<APlayerController> ExpectedController(Controller);
	return Web->RequestPlayerLogout([WeakThis, ExpectedController, SteamId, CharacterId, SessionId]()
	{
		const auto* Lobby = WeakThis.Get();
		if (!Lobby || !Lobby->IsLobbyController(ExpectedController.Get())) return false;
		UGameInstance* GI = Lobby->GetGameInstance();
		const auto* CurrentWeb = GI->GetSubsystem<UHttpWebManager>();
		const auto* CurrentFlow = GI->GetSubsystem<URPGDungeonSessionSubsystem>();
		const auto* Auth = GI->GetSubsystem<URPGSteamAuthSubsystem>();
		const auto* Steam = GI->GetSubsystem<URPGSteamLobbySubsystem>();
		auto* Player = ExpectedController.IsValid() ? ExpectedController->GetLocalPlayer() : nullptr;
		auto* Trades = Player ? Player->GetSubsystem<URPGTradeSubsystem>() : nullptr;
		auto* Auctions = Player ? Player->GetSubsystem<URPGAuctionSubsystem>() : nullptr;
        auto* Riding = Player ? Player->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr;
        auto* Shop = Player ? Player->GetSubsystem<URPGShopSubsystem>() : nullptr;
		return CurrentWeb && CurrentFlow && Auth && Steam
            && (!Riding || !Riding->BlocksTransitions())
            && (!Shop || !Shop->BlocksTransitions())
			&& (!Trades || !Trades->BlocksTransitions())
			&& (!Auctions || !Auctions->BlocksTransitions())
			&& CurrentWeb->GetAuthenticatedSteamId() == SteamId
			&& CurrentFlow->GetSelectedCharacterId() == CharacterId
			&& CurrentFlow->GetCurrentDungeonSession().DungeonSessionId == SessionId
			&& !HasUnresolvedLogoutSession(CurrentFlow->GetCurrentDungeonSession()) && !CurrentFlow->HasUnresolvedDungeonAbandonment()
			&& !CurrentFlow->HasUnresolvedDeparture() && !CurrentFlow->HasDepartureRecoveryError()
			&& !Auth->IsLoginRequestInFlight() && !Steam->IsInPartyLobby() && !Steam->IsLobbyRequestInFlight()
			&& CurrentFlow->GetFlowState() != ERPGDungeonClientFlowState::Connecting
			&& CurrentFlow->GetFlowState() != ERPGDungeonClientFlowState::ReturningToLobby;
	}, [WeakThis](const bool bSuccess)
	{
		if (auto* Lobby = WeakThis.Get(); Lobby && !Lobby->bShuttingDown)
		{
			if (bSuccess)
				Lobby->GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>()->ResetDungeonFlow(false);
			Lobby->OnLogoutCompleted.Broadcast(bSuccess);
		}
	});
}

bool URPGOnlineLobbySubsystem::TickLobby(float)
{
	UWorld* World = GetGameInstance()->GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!bAutoShowOnlineLobby || !IsLobbyController(PC))
	{
		if (LobbyWidget) LobbyWidget->RemoveFromParent();
		LobbyWidget = nullptr;
		if (bAutoShowOnlineLobby && IsCharacterCustomizationController(PC)) ShowCharacterCustomization(PC);
		return true;
	}
	if (LobbyWidget && (LobbyWidget->GetWorld() != World || LobbyWidget->GetOwningPlayer() != PC || !LobbyWidget->IsInViewport()))
	{
		LobbyWidget->RemoveFromParent();
		LobbyWidget = nullptr;
	}
	const auto* Flow = GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
	if (IsFrontendTravelPending()) return true;
	if (IsSeparateGameplayLobbyController(PC) && Flow && Flow->GetSelectedCharacterId().IsEmpty()
		&& !Flow->IsRequestInFlight() && !HasFrontendTravelFailed() && OpenCharacterSelection(PC)) return true;
	if (!LobbyWidget)
	{
		LobbyWidget = CreateWidget<URPGOnlineLobbyWidget>(PC, URPGOnlineLobbyWidget::StaticClass());
		if (LobbyWidget)
		{
			LobbyWidget->AddToViewport(120);
			if (bRegionSeatRejected)
			{
				bRegionSeatRejected = false;
				const auto* Web = GetGameInstance()->GetSubsystem<UHttpWebManager>();
				if (Web && Web->HasAccessToken())
				{
					if (auto* Notice = CreateWidget<URPGPlayerNoticeWidget>(PC, URPGPlayerNoticeWidget::StaticClass()))
					{
						Notice->UseManualNotices();
						Notice->AddToViewport(121);
						Notice->SetAnchorsInViewport(FAnchors(.5f, .14f));
						Notice->SetAlignmentInViewport(FVector2D(.5f, 0.f));
						Notice->ShowNotice(NSLOCTEXT("RPGOnlineLobby", "RegionSeatRejected",
							"지역 입장권을 사용할 수 없습니다. 로비에서 지역 입장을 다시 선택하세요."));
					}
				}
			}
			if (IsCharacterSelectionController(PC))
			{
				FInputModeUIOnly Input;
				Input.SetWidgetToFocus(LobbyWidget->TakeWidget());
				PC->SetInputMode(Input);
			}
			else
			{
				FInputModeGameAndUI Input;
				Input.SetWidgetToFocus(LobbyWidget->TakeWidget());
				Input.SetHideCursorDuringCapture(false);
				PC->SetInputMode(Input);
			}
			PC->bShowMouseCursor = true;
		}
	}
	return true;
}
