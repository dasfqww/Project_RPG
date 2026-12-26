#include "UI/Lobby/RPGOnlineLobbyWidget.h"
#include "UI/Narrative/RPGQuestJournal.h"
#include "Components/ScrollBox.h"
#include "Blueprint/WidgetTree.h"
#include "Achievements/RPGAchievementPanel.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Online/RPGOnlineLobbySubsystem.h"
#include "Progression/RPGClassTutorial.h"
#include "UI/Lobby/RPGOnlineLobbyDevelopmentProfile.h"
#include "UI/Lobby/RPGCharacterConfigurationWidget.h"
#include "UI/Lobby/RPGEquipmentGrowthWidget.h"
#include "UI/Lobby/RPGTradeWidget.h"
#include "Trading/RPGTradeSubsystem.h"
#include "Auction/RPGAuctionSubsystem.h"
#include "UI/Lobby/RPGAuctionWidget.h"
#include "Shop/RPGShopSubsystem.h"
#include "UI/Shop/RPGShopWidget.h"
#include "UI/Riding/RPGRidingCollectionWidget.h"
#include "Riding/RPGRidingCollectionSubsystem.h"
#include "Riding/RPGRidingComponent.h"
#include "UI/Lobby/RPGOnlineLobbyLayout.h"
#include "UI/Lobby/RPGTutorialEntryPolicy.h"
#include "UI/Narrative/RPGNarrativeDialogueWidget.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Manager/UIManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

void URPGOnlineLobbyWidget::BuildMenuContent(UVerticalBox& Parent)
{
	MenuContent = WidgetTree->ConstructWidget<UVerticalBox>();
	Parent.AddChildToVerticalBox(MenuContent);
	auto* Groups = RPGOnlineLobbyLayout::Columns(*WidgetTree, *MenuContent);
	auto Group = [&](FName Name, const FText& Title)
	{
		auto* Column = RPGOnlineLobbyLayout::Column(*WidgetTree, *Groups, 390.f);
		return RPGOnlineLobbyLayout::Section(*WidgetTree, *Column, Name, Title, true);
	};
	auto* Rows = Group(TEXT("LobbyMenuSection"), NSLOCTEXT("RPGFrontend", "Adventure", "모험"));
	auto Add = [&](FName Name, const FText& Text)
	{
		auto* Button = RPGOnlineLobbyLayout::Action(*WidgetTree, *Rows, Name, Text);
		Buttons.Add(Name, Button);
	};
	Add(TEXT("StartTutorialButton"), NSLOCTEXT("RPGFrontend", "Tutorial", "튜토리얼 입장"));
	Add(TEXT("ReloadTutorialProgressButton"), NSLOCTEXT("RPGFrontend", "ReloadProgress", "진행 정보 다시 확인"));
	Add(TEXT("OpenDungeonMenuButton"), NSLOCTEXT("RPGFrontend", "Dungeons", "던전 · 파티"));
	Add(TEXT("OpenQuestJournalButton"), NSLOCTEXT("RPGFrontend", "QuestJournal", "의뢰 수첩"));
	Add(TEXT("OpenStoryMenuButton"), NSLOCTEXT("RPGFrontend", "Story", "인물과 이야기"));

	Rows = Group(TEXT("LobbyGrowthSection"), NSLOCTEXT("RPGFrontend", "Growth", "성장 · 수집"));
	Add(TEXT("OpenSkillMenuButton"), NSLOCTEXT("RPGFrontend", "Skills", "스킬 구성"));
	Add(TEXT("OpenEquipmentMenuButton"), NSLOCTEXT("RPGFrontend", "Equipment", "장비 성장 · 제작"));
	Add(TEXT("OpenRidingCollectionButton"), NSLOCTEXT("RPGFrontend", "RidingCollection", "탈것 보관함"));
	if (auto* Achievements = CreateWidget<URPGAchievementPanel>(GetOwningPlayer(), URPGAchievementPanel::StaticClass()))
		Rows->AddChildToVerticalBox(Achievements);

	Rows = Group(TEXT("LobbyTradeSection"), NSLOCTEXT("RPGFrontend", "TradeGroup", "상점 · 거래"));
	Add(TEXT("OpenShopMenuButton"), NSLOCTEXT("RPGFrontend", "Shop", "상점"));
	Add(TEXT("OpenTradeMenuButton"), NSLOCTEXT("RPGFrontend", "Trade", "거래 내역"));
	Add(TEXT("OpenAuctionMenuButton"), NSLOCTEXT("RPGFrontend", "Auction", "경매 내역 · 처리 결과"));

	Rows = &Parent;
	Add(TEXT("CloseLobbyDetailsButton"), NSLOCTEXT("RPGFrontend", "MenuHome", "로비 메뉴로 돌아가기"));
	TutorialStatusText = RPGOnlineLobbyLayout::Text(*WidgetTree, *Rows, TEXT("TutorialEntryStatus"), FText::GetEmpty());
}

bool URPGOnlineLobbyWidget::HasCompletedTutorial() const
{
	if (!Flow || !HasOwnedSelection()) return false;
	if (const auto* Saved = ConfigurationPanel ? ConfigurationPanel->GetConfirmedProgression() : nullptr)
		if ((Saved->Milestones & 1) != 0) return true;
	const auto Session = Flow->GetCurrentDungeonSession();
	return Session.DungeonId.Equals(TEXT("Progression.Training"), ESearchCase::CaseSensitive)
		&& Session.State.Equals(TEXT("Cleared"), ESearchCase::CaseSensitive)
		&& Session.Members.ContainsByPredicate([&](const FRPGDungeonSessionMember& Member)
			{ return Member.CharacterId == Flow->GetSelectedCharacterId(); });
}

FString URPGOnlineLobbyWidget::GetPracticeEntryDungeonId() const
{
	const auto Profile = RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), IsDevelopmentUIEnabled());
	const auto* Progress = ConfigurationPanel ? ConfigurationPanel->GetConfirmedProgression() : nullptr;
	return Profile.EntryDungeonId(Progress ? Progress->Milestones : 0);
}

bool URPGOnlineLobbyWidget::CanStartTutorial() const
{
	const auto Profile = RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), IsDevelopmentUIEnabled());
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	const auto* Progress = ConfigurationPanel ? ConfigurationPanel->GetConfirmedProgression() : nullptr;
	const bool bIntro1 = Profile.bIntro1 && Progress && (Progress->Milestones & 1) != 0;
	return !IsServiceAdmissionBlocked(TEXT("StartTutorialButton")) && Profile.bTraining && Profile.Error.IsEmpty() && (!HasCompletedTutorial() || bIntro1) && Lobby && Lobby->IsLobbyController(GetOwningPlayer())
		&& ConfigurationPanel && ConfigurationPanel->GetConfirmedProgression()
		&& bPreparationOpen && Web && Web->HasAccessToken() && !Web->GetAuthenticatedSteamId().IsEmpty()
		&& Flow && HasOwnedSelection() && !Flow->IsRequestInFlight() && !Flow->HasUnresolvedDungeonAbandonment()
		&& !Flow->HasDepartureRecoveryError() && !IsFrontendRequestInFlight()
		&& (!Steam || (!Steam->IsInPartyLobby() && !Steam->IsLobbyRequestInFlight()))
		&& (!ConfigurationPanel || !ConfigurationPanel->HasUnsavedChanges());
}

void URPGOnlineLobbyWidget::OpenSkillMenu()
{
	if (!CanUse(TEXT("OpenSkillMenuButton"))) return;
	bSkillMenuOpen = true; bDungeonMenuOpen = bEquipmentMenuOpen = false; RefreshPresentation();
	if (ConfigurationPanel && RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), IsDevelopmentUIEnabled()).bTraining)
		ConfigurationPanel->EnsureInitialLoad();
}

void URPGOnlineLobbyWidget::ReloadTutorialProgress()
{
	if (!CanUse(TEXT("ReloadTutorialProgressButton")) || !ConfigurationPanel
		|| ConfigurationPanel->HasUnsavedChanges() || ConfigurationPanel->HasUnresolvedSave()) return;
	ConfigurationPanel->LoadSavedConfiguration();
}

void URPGOnlineLobbyWidget::OpenEquipmentMenu()
{
	if (!CanUse(TEXT("OpenEquipmentMenuButton"))) return;
	bEquipmentMenuOpen = true; bSkillMenuOpen = bDungeonMenuOpen = false;
	RefreshPresentation();
	if (EquipmentPanel) EquipmentPanel->OpenScreen();
}

bool URPGOnlineLobbyWidget::CanUseTrading() const
{
	return bPreparationOpen && !bTutorialEntryActive && CanUseCharacterConfiguration(false, false)
		&& Flow && !Flow->HasUnresolvedDeparture() && !Flow->HasDepartureRecoveryError() && !Flow->HasUnresolvedDungeonAbandonment()
		&& (!ConfigurationPanel || (!ConfigurationPanel->IsRequestInFlight() && !ConfigurationPanel->HasUnresolvedSave() && !ConfigurationPanel->HasUnsavedChanges()))
		&& (!EquipmentPanel || (!EquipmentPanel->IsBusy() && !EquipmentPanel->HasUnresolvedCommand()));
}
void URPGOnlineLobbyWidget::OpenTradeMenu()
{
	if (!CanUseTrading()) return;
	auto* Trades = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGTradeSubsystem>() : nullptr;
	if (!Trades || !Trades->IsAvailable()) return;
	const auto Owner = Trades->GetTradeOwner();
	if (!Owner) return;
	if (TradePanel && TradePanel->IsInViewport()) { TradePanel->SetKeyboardFocus(); return; }
	TradePanel = CreateWidget<URPGTradeWidget>(GetOwningPlayer(), URPGTradeWidget::StaticClass());
	if (TradePanel)
	{
		TradePanel->OnClosed.AddUObject(this, &ThisClass::HandleTradeClosed);
		auto* Panel = TradePanel.Get();
		Panel->SetTradeOwner(Owner.ToSharedRef());
		if (!UUIManager::Get(this)->OpenPanel(*Panel, 140,
			FSimpleDelegate::CreateUObject(Panel, &URPGTradeWidget::CloseScreen), ERPGPanelInput::PreserveInputMode))
		{
			Panel->CloseScreen();
			if (TradePanel == Panel) TradePanel = nullptr;
		}
	}
}
void URPGOnlineLobbyWidget::HandleTradeClosed()
{
	if (!UUIManager::Get(this)->HasUIOpen() && CanUseTrading())
		if (auto* Button = Buttons.FindRef(TEXT("OpenTradeMenuButton")).Get(); Button && Button->GetIsEnabled() && Button->IsVisible())
			Button->SetUserFocus(GetOwningPlayer());
}

bool URPGOnlineLobbyWidget::CanOpenAuctionMenu() const
{
	return bPreparationOpen && !bTutorialEntryActive && CanUseCharacterConfiguration(false,false);
}

bool URPGOnlineLobbyWidget::CanUseRidingCollection() const { return CanUseTrading(); }
void URPGOnlineLobbyWidget::OpenRidingCollection()
{
	if (!CanUseRidingCollection()) return;
	auto* Owner = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr;
	const auto Reader = Owner ? Owner->GetReader() : nullptr;
	if (!Reader) return;
	if (RidingCollectionPanel && RidingCollectionPanel->IsInViewport()) { RidingCollectionPanel->SetKeyboardFocus(); return; }
	RidingCollectionPanel = CreateWidget<URPGRidingCollectionWidget>(GetOwningPlayer(), URPGRidingCollectionWidget::StaticClass());
	if (RidingCollectionPanel)
	{
		auto* Panel = RidingCollectionPanel.Get();
		const TWeakObjectPtr<URPGRidingCollectionSubsystem> Weak(Owner);
		Panel->OnClosed.AddUObject(this, &ThisClass::HandleRidingCollectionClosed);
		Panel->SetReadOwner(Reader.ToSharedRef(), [Weak](const FString& Id)
			{ const auto* Subsystem = Weak.Get(); return Subsystem ? Subsystem->DescribeMount(Id) : FText::GetEmpty(); });
        const TWeakObjectPtr<APlayerController> RidingController(GetOwningPlayer());
        Panel->SetMountAction([RidingController](const FRPGRidingSelector& Selector)
        {
            const auto* PC = RidingController.Get();
            APawn* Pawn = PC && PC->IsLocalController() ? PC->GetPawn().Get() : nullptr;
            auto* Riding = Pawn ? Pawn->FindComponentByClass<URPGRidingComponent>() : nullptr;
            if (!IsValid(Riding) || !Riding->IsRegistered()) return false;
            const auto State = Riding->GetRidingState();
            if (!State.Key.RiderEpoch.IsValid() || !RPGRiding::IsCanonical(State)) return false;
            Riding->RequestSetMounted(true, Selector);
            return true;
        });
		if (const auto Registration = Owner->GetRegistrationClient()) Panel->SetRegistrationOwner(Registration.ToSharedRef());
		if (const auto Preferences = Owner->GetPreferencesClient()) Panel->SetPreferencesOwner(Preferences.ToSharedRef());
		if (RidingCollectionPanel == Panel && Panel->GetVisibility() != ESlateVisibility::Collapsed)
        {
            if (UUIManager::Get(this)->OpenPanel(*Panel, 146,
                FSimpleDelegate::CreateUObject(Panel, &URPGRidingCollectionWidget::HandleEscape), ERPGPanelInput::PreserveInputMode))
            {
                if (!Reader->GetCollection()) Reader->Read();
            }
            else Panel->CloseScreen();
        }
	}
}
void URPGOnlineLobbyWidget::HandleRidingCollectionClosed()
{
	if (auto* Owner = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr) Owner->ReleaseReader();
	RidingCollectionPanel = nullptr;
	if (!UUIManager::Get(this)->HasUIOpen() && CanUseRidingCollection())
		if (auto* Button = Buttons.FindRef(TEXT("OpenRidingCollectionButton")).Get(); Button && Button->GetIsEnabled() && Button->IsVisible())
			Button->SetUserFocus(GetOwningPlayer());
}
void URPGOnlineLobbyWidget::OpenAuctionMenu()
{
	if(!CanOpenAuctionMenu())return;
	auto* Subsystem=GetOwningLocalPlayer()?GetOwningLocalPlayer()->GetSubsystem<URPGAuctionSubsystem>():nullptr;
	const auto Owner=Subsystem?Subsystem->GetCoordinator():nullptr;
	if(!Owner || !Owner->GetScreenView().bAvailable)return;
	if(AuctionPanel && AuctionPanel->IsInViewport()){AuctionPanel->SetKeyboardFocus();return;}
	AuctionPanel=CreateWidget<URPGAuctionWidget>(GetOwningPlayer(),URPGAuctionWidget::StaticClass());
	if (AuctionPanel)
	{
		auto* Panel = AuctionPanel.Get();
		Panel->OnClosed.AddUObject(this, &ThisClass::HandleAuctionClosed);
		Panel->SetOwner(Owner.ToSharedRef());
		if (!UUIManager::Get(this)->OpenPanel(*Panel, 145,
			FSimpleDelegate::CreateUObject(Panel, &URPGAuctionWidget::CloseScreen), ERPGPanelInput::PreserveInputMode))
		{
			Panel->CloseScreen();
			if (AuctionPanel == Panel) AuctionPanel = nullptr;
		}
	}
}
void URPGOnlineLobbyWidget::HandleAuctionClosed()
{
	if(!UUIManager::Get(this)->HasUIOpen() && CanOpenAuctionMenu())if(auto* Button=Buttons.FindRef(TEXT("OpenAuctionMenuButton")).Get();Button && Button->GetIsEnabled() && Button->IsVisible())
		Button->SetUserFocus(GetOwningPlayer());
}

bool URPGOnlineLobbyWidget::CanOpenShopMenu() const
{
	// Recovery must stay reachable while this shop owns an unresolved command.
	// Do not call CurrentPresentation/IsFrontendRequestInFlight from this context guard.
	return bPreparationOpen && !bTutorialEntryActive
		&& CanUseCharacterConfiguration(false, false);
}

void URPGOnlineLobbyWidget::OpenShopMenu()
{
	if (!CanOpenShopMenu()) return;
	auto* Shop = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGShopSubsystem>() : nullptr;
	const auto Owner = Shop ? Shop->GetCoordinator() : nullptr;
	if (!Owner || !Owner->GetView().bAvailable) return;
	if (ShopPanel && ShopPanel->IsInViewport()) { ShopPanel->SetKeyboardFocus(); return; }
	ShopPanel = CreateWidget<URPGShopWidget>(GetOwningPlayer(), URPGShopWidget::StaticClass());
	if (ShopPanel)
	{
		auto* Panel = ShopPanel.Get();
		Panel->OnClosed.AddUObject(this, &ThisClass::HandleShopClosed);
		Panel->SetShopOwner(Owner.ToSharedRef());
		if (ShopPanel == Panel && !UUIManager::Get(this)->OpenPanel(*Panel, 150,
			FSimpleDelegate::CreateUObject(Panel, &URPGShopWidget::HandleEscape), ERPGPanelInput::PreserveInputMode))
		{
			Panel->CloseScreen();
		}
	}
}

void URPGOnlineLobbyWidget::HandleShopClosed()
{
	ShopPanel = nullptr;
	if (!IsInViewport()) return;
	RefreshPresentation();
	if (!UUIManager::Get(this)->HasUIOpen() && CanOpenShopMenu())
		if (auto* Button = Buttons.FindRef(TEXT("OpenShopMenuButton")).Get(); Button && Button->GetIsEnabled() && Button->IsVisible())
			Button->SetUserFocus(GetOwningPlayer());
}

bool URPGOnlineLobbyWidget::CanOpenNarrativeDialogues() const
{
	return bPreparationOpen && !bTutorialEntryActive
		&& CanUseCharacterConfiguration(false, false) && !HasUnfinishedDungeonSelection()
		&& Flow && !Flow->HasUnresolvedDeparture() && !Flow->HasDepartureRecoveryError()
		&& !Flow->HasUnresolvedDungeonAbandonment()
		&& (!ConfigurationPanel || (!ConfigurationPanel->IsRequestInFlight() && !ConfigurationPanel->HasUnresolvedSave()))
		&& (!EquipmentPanel || (!EquipmentPanel->IsBusy() && !EquipmentPanel->HasUnresolvedCommand()));
}
void URPGOnlineLobbyWidget::OpenQuestJournal()
{
    if (CanOpenNarrativeDialogues()) URPGQuestJournal::Toggle(GetOwningPlayer(), true);
}
void URPGOnlineLobbyWidget::OpenStoryMenu() { OpenNarrativeDialogues(); }
bool URPGOnlineLobbyWidget::OpenNarrativeDialogues()
{
	if (!CanOpenNarrativeDialogues()) return false;
	if (NarrativePanel && NarrativePanel->IsInViewport()) return true;
	FGuid Character;
	if (!FGuid::Parse(Flow->GetSelectedCharacterId(), Character) || !Character.IsValid()) return false;
	auto* Panel = CreateWidget<URPGNarrativeDialogueWidget>(GetOwningPlayer(), URPGNarrativeDialogueWidget::StaticClass());
	if (!Panel || !Panel->OpenForCharacter(Character)) return false;
	Panel->SetIsFocusable(true);
	NarrativePanel = Panel;
	if (!UUIManager::Get(this)->OpenPanel(*Panel, 130,
		FSimpleDelegate::CreateUObject(Panel, &URPGNarrativeDialogueWidget::CloseScreen), ERPGPanelInput::PreserveInputMode))
	{
		Panel->CloseScreen();
		NarrativePanel = nullptr;
		return false;
	}
	return true;
}

void URPGOnlineLobbyWidget::OpenDungeonMenu()
{
	if (!CanUse(TEXT("OpenDungeonMenuButton"))) return;
	bDungeonMenuOpen = true; bSkillMenuOpen = bEquipmentMenuOpen = false; RefreshPresentation();
}

void URPGOnlineLobbyWidget::CloseLobbyDetails()
{
	if (!CanUse(TEXT("CloseLobbyDetailsButton"))) return;
	bSkillMenuOpen = bDungeonMenuOpen = bEquipmentMenuOpen = false; RefreshPresentation();
}

void URPGOnlineLobbyWidget::StartTutorial()
{
	if (!CanStartTutorial() || bTutorialEntryActive) return;
	UIError.Reset(); TutorialEntryFailure = FText::GetEmpty();
	bSkillMenuOpen = bDungeonMenuOpen = bEquipmentMenuOpen = false;
	TutorialAccount = Web->GetAuthenticatedSteamId(); TutorialCharacter = Flow->GetSelectedCharacterId();
	TutorialDungeonId = GetPracticeEntryDungeonId();
	bTutorialEntryActive = bTutorialResolvingSession = true;
	TutorialDeadline = FPlatformTime::Seconds() + 150.0;
	// Retry only an existing captured command after an explicit user action.
	// Otherwise resolve this character's real membership before creating anything.
	const bool bStarted = Flow->HasUnresolvedDeparture() ? Flow->RetryDeparture()
		: Flow->HasActiveDungeonSession() ? Flow->RefreshDungeonSession() : Flow->ResumeDungeonSession();
	if (!bStarted) StopTutorialEntry();
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::StopTutorialEntry()
{
	bTutorialEntryActive = bTutorialResolvingSession = false;
	TutorialAccount.Reset(); TutorialCharacter.Reset(); TutorialDungeonId.Reset();
	TutorialEntryFailure = NSLOCTEXT("RPGFrontend", "PracticeFailed", "실습 입장을 준비하지 못했습니다. 연결을 확인한 뒤 다시 시도해 주세요. 기존 진행 정보는 유지됩니다.");
}

void URPGOnlineLobbyWidget::AdvanceTutorialEntry()
{
	if (!bTutorialEntryActive || bAdvancingTutorial) return;
	TGuardValue<bool> Guard(bAdvancingTutorial, true);
	if (!Web || !Flow || !Web->HasAccessToken() || Web->GetAuthenticatedSteamId() != TutorialAccount
		|| Flow->GetSelectedCharacterId() != TutorialCharacter || !HasOwnedSelection()
		|| FPlatformTime::Seconds() > TutorialDeadline || Flow->GetFlowState() == ERPGDungeonClientFlowState::Error
		|| !Flow->GetLastErrorCode().IsEmpty())
	{ StopTutorialEntry(); RefreshPresentation(); return; }
	if (Flow->IsRequestInFlight()) return;
	const auto State = Flow->GetFlowState();
	if (State != ERPGDungeonClientFlowState::Idle && State != ERPGDungeonClientFlowState::InSession) return;
	bTutorialResolvingSession = false;
	const auto Decision = FRPGTutorialEntryPolicy::Decide(Flow->GetCurrentDungeonSession(), TutorialCharacter,
		Flow->IsRequestInFlight(), Flow->HasUnresolvedDeparture(), !Flow->GetDungeonAdmissionBlockReason().IsEmpty(), TutorialDungeonId);
	bool bStarted = true;
	switch (Decision)
	{
	case ERPGTutorialEntryAction::Create:
		bStarted = Flow->CreateDungeonSession(TutorialDungeonId, TEXT("Normal")); break;
	case ERPGTutorialEntryAction::Depart:
		bStarted = Flow->CanSetDeparture(false) && Flow->SetDeparture(false); break;
	case ERPGTutorialEntryAction::Connect:
		bStarted = CurrentPresentation().bCanEnter && Flow->ConnectToDungeon(GetOwningPlayer(), Flow->GetCurrentDungeonSession().ServerAddress); break;
	case ERPGTutorialEntryAction::Reject:
		bStarted = false; break;
	case ERPGTutorialEntryAction::Wait: break;
	}
	if (!bStarted) StopTutorialEntry();
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::RefreshMenuPresentation()
{
	const bool bAuth = Web && Web->HasAccessToken();
	const bool bHome = bAuth && bPreparationOpen;
	const auto SetVisible = [](UWidget* Widget, bool bVisible) { if (Widget) Widget->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); };
	const bool bDetails = bSkillMenuOpen || bDungeonMenuOpen || bEquipmentMenuOpen;
	const bool bShowMenu = bHome && !bDetails;
	if (MenuContent && PageScroll && MenuContent->IsVisible() != bShowMenu)
		PageScroll->ScrollToStart();
	SetVisible(MenuContent, bShowMenu);
	// Party setup keeps lobby chat. Editors use the full scroll area for their controls.
	SetVisible(GetWidgetFromName(TEXT("LobbyOverview")), bShowMenu || (bHome && bDungeonMenuOpen));
	SetVisible(ConfigurationSection, bHome && bSkillMenuOpen);
	SetVisible(EquipmentSection, bHome && bEquipmentMenuOpen);
	if (EquipmentPanel) EquipmentPanel->SetScreenOpen(bHome && bEquipmentMenuOpen);
	SetVisible(DungeonSection, bHome && bDungeonMenuOpen);
	const bool bSteamAvailable = !FParse::Param(FCommandLine::Get(), TEXT("nosteam"))
		|| (Steam && (Steam->IsInPartyLobby() || Steam->HasPendingPartyInvite()));
	SetVisible(SteamSection, bHome && bDungeonMenuOpen && bSteamAvailable);
	SetVisible(DevelopmentSessionSection, bHome && bDungeonMenuOpen && FParse::Param(FCommandLine::Get(), TEXT("RPGAdvancedLobby")));
	const auto Profile = RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), IsDevelopmentUIEnabled());
	auto Control = [&](FName Name, bool bEnabled, bool bVisible)
	{
		if (auto* Button = Buttons.FindRef(Name).Get()) { Button->SetIsEnabled(bEnabled); RPGOnlineLobbyLayout::SetControlVisibility(*Button, bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); }
	};
	Control(TEXT("StartTutorialButton"), CanStartTutorial() && !bTutorialEntryActive, bHome && Profile.bTraining);
	const auto* Progress = ConfigurationPanel ? ConfigurationPanel->GetConfirmedProgression() : nullptr;
	const bool bIntro3Entry = Profile.bIntro3 && Progress && (Progress->Milestones & 4) != 0;
	const bool bIntro2Entry = Profile.bIntro2 && Progress && (Progress->Milestones & 2) != 0;
	const bool bIntro1Entry = Profile.bIntro1 && Progress && (Progress->Milestones & 1) != 0;
	Control(TEXT("ReloadTutorialProgressButton"), bHome && !bTutorialEntryActive && ConfigurationPanel
		&& !ConfigurationPanel->IsRequestInFlight() && !ConfigurationPanel->HasUnsavedChanges()
		&& !ConfigurationPanel->HasUnresolvedSave() && CanUseCharacterConfiguration(false, false), bHome && Profile.bTraining && !Progress);
	if (auto* Button = Buttons.FindRef(TEXT("StartTutorialButton")).Get())
		if (auto* Label = Cast<UTextBlock>(Button->GetContent()))
			Label->SetText(bIntro3Entry ? NSLOCTEXT("RPGFrontend", "Intro3Entry", "입문 3 입장")
				: bIntro2Entry ? NSLOCTEXT("RPGFrontend", "Intro2Entry", "입문 2 입장")
				: bIntro1Entry ? NSLOCTEXT("RPGFrontend", "Intro1Entry", "입문 1 입장")
				: HasCompletedTutorial() ? NSLOCTEXT("RPGFrontend", "TutorialDone", "튜토리얼 완료")
				: NSLOCTEXT("RPGFrontend", "Tutorial", "튜토리얼 입장"));
	Control(TEXT("OpenSkillMenuButton"), bHome && !bTutorialEntryActive, bHome);
	Control(TEXT("OpenEquipmentMenuButton"), bHome && CanUseEquipmentGrowth(false, false), bHome);
	Control(TEXT("OpenQuestJournalButton"), CanOpenNarrativeDialogues(), bHome);
	Control(TEXT("OpenStoryMenuButton"), CanOpenNarrativeDialogues(), bHome);
	auto* Trades = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGTradeSubsystem>() : nullptr;
	Control(TEXT("OpenTradeMenuButton"), CanUseTrading(), bHome && Trades && Trades->IsAvailable());
	auto* Auctions=GetOwningLocalPlayer()?GetOwningLocalPlayer()->GetSubsystem<URPGAuctionSubsystem>():nullptr;
	const auto AuctionOwner=Auctions?Auctions->GetCoordinator():nullptr;
	Control(TEXT("OpenAuctionMenuButton"),CanOpenAuctionMenu(),bHome && AuctionOwner && AuctionOwner->GetScreenView().bAvailable);
	auto* Shop = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGShopSubsystem>() : nullptr;
	const auto ShopOwner = Shop ? Shop->GetCoordinator() : nullptr;
	const bool bShopAvailable = ShopOwner && ShopOwner->GetView().bAvailable;
	Control(TEXT("OpenShopMenuButton"), CanOpenShopMenu() && bShopAvailable, bHome);
	if (auto* Button = Buttons.FindRef(TEXT("OpenShopMenuButton")).Get())
		if (auto* Label = Cast<UTextBlock>(Button->GetContent()))
			Label->SetText(ShopOwner && ShopOwner->BlocksTransitions()
				? NSLOCTEXT("RPGFrontend", "ShopRecovery", "상점 · 거래 결과 확인") : NSLOCTEXT("RPGFrontend", "Shop", "상점"));
	if (ShopPanel && (!bHome || !bShopAvailable)) ShopPanel->CloseScreen();
	Control(TEXT("OpenRidingCollectionButton"), CanUseRidingCollection(), bHome);
	if (RidingCollectionPanel && !CanUseRidingCollection()) RidingCollectionPanel->CloseScreen();
	if (NarrativePanel && NarrativePanel->IsInViewport()
		&& (!CanOpenNarrativeDialogues() || NarrativePanel->GetCharacterId().ToString(EGuidFormats::DigitsWithHyphensLower) != Flow->GetSelectedCharacterId()))
		NarrativePanel->CloseScreen();
	Control(TEXT("OpenDungeonMenuButton"), bHome && !bTutorialEntryActive, bHome && (!Profile.bTraining || Profile.bChapterOne));
	Control(TEXT("CloseLobbyDetailsButton"), bHome && !bTutorialEntryActive, bHome && bDetails);
	RefreshNextStepPresentation();
	if (TutorialStatusText)
	{
		TutorialStatusText->SetText(bTutorialEntryActive ? NSLOCTEXT("RPGFrontend", "TutorialPreparing", "튜토리얼을 준비하고 있습니다. 잠시 기다려 주세요.") : TutorialEntryFailure);
		// The training profile already reports the same progress or error in the pinned header.
		SetVisible(TutorialStatusText, !Profile.bTraining && (bTutorialEntryActive || !TutorialEntryFailure.IsEmpty()));
	}
	// Keep session, error and recovery guidance visible over routine tutorial tips.
	if (bHome && Profile.bTraining && (bTutorialEntryActive || !TutorialEntryFailure.IsEmpty()
		|| (!bDetails && StatusText && StatusText->GetText().IsEmpty())))
	{
		const auto* Tutorial = Progress ? FRPGClassTutorial::Find(Progress->ClassId.PrimaryAssetName) : nullptr;
		// ChapterOne keeps the last practice repeatable and offers the boss through the dungeon menu.
		constexpr int32 PracticeMask = 1 | 2 | 4 | 8;
		const bool bFirstBossUnlocked = Profile.bChapterOne && Progress && (Progress->Milestones & PracticeMask) == PracticeMask;
		const bool bNormalBossCleared = bFirstBossUnlocked && (Progress->Milestones & 16) != 0;
		if (StatusText) StatusText->SetText(bTutorialEntryActive
			? NSLOCTEXT("RPGFrontend", "Preparing", "튜토리얼 입장 준비 중")
			: !TutorialEntryFailure.IsEmpty() ? TutorialEntryFailure
			: bNormalBossCleared ? NSLOCTEXT("RPGFrontend", "FirstBossCleared", "첫 보스 일반 난이도를 완료했습니다.")
			: bFirstBossUnlocked ? NSLOCTEXT("RPGFrontend", "FirstBossUnlocked", "입문 실습을 모두 마쳤습니다. 첫 보스에 도전할 수 있습니다.")
			: bIntro3Entry ? NSLOCTEXT("RPGFrontend", "Intro3Ready", "기여·보호·탈출 실습에 입장할 수 있습니다. 세 목표를 같은 시도에 성공하세요.")
			: bIntro2Entry ? NSLOCTEXT("RPGFrontend", "Intro2Ready", "공격 기회 실습에 입장할 수 있습니다. 예고 뒤 열린 기회를 확인하세요.")
			: bIntro1Entry ? NSLOCTEXT("RPGFrontend", "Intro1Ready", "접근 실습에 입장할 수 있습니다. 새 스킬은 스킬 구성에서 편성·저장해 주세요.")
			: HasCompletedTutorial() ? NSLOCTEXT("RPGFrontend", "TrainingFinished", "튜토리얼을 완료했습니다. 로비에서 캐릭터와 스킬을 확인해 보세요.")
			: !Progress ? NSLOCTEXT("RPGFrontend", "CheckProgress", "캐릭터의 진행 정보를 확인하고 있습니다. 연결을 확인하거나 진행 정보를 다시 읽어 주세요.")
			: NSLOCTEXT("RPGFrontend", "LobbyReady", "캐릭터 준비가 끝났습니다. 튜토리얼을 시작해 보세요."));
		if (NextStepText) NextStepText->SetText(bTutorialEntryActive ? FText::GetEmpty()
			: bNormalBossCleared ? NSLOCTEXT("RPGFrontend", "AfterFirstBoss", "던전 · 파티에서 일반 난이도를 다시 선택하거나 고난도에 도전하세요.")
			: bFirstBossUnlocked ? FText::Format(NSLOCTEXT("RPGFrontend", "BeforeFirstBoss", "던전 · 파티에서 {0} 일반 난이도를 선택하세요."),
				GetDungeonDisplayName(TEXT("Progression.FirstBoss")))
			: bIntro3Entry && Tutorial && !Tutorial->ContributionHint.IsEmpty() ? Tutorial->ContributionHint
			: bIntro3Entry ? NSLOCTEXT("RPGFrontend", "BeforeIntro3", "다음 단계: 무력화 기여 후 생존자를 지키고, 방어 종료 뒤 안전지점으로 이동하세요.")
			: bIntro2Entry ? NSLOCTEXT("RPGFrontend", "BeforeIntro2", "다음 단계: 입문 2 입장을 누르고 서로 다른 공격 기회에 두 번 적중하세요.")
			: bIntro1Entry && Tutorial ? FText::Format(NSLOCTEXT("RPGFrontend", "BeforeClassIntro1", "{0} 및 {1} 스킬을 편성·저장한 뒤 입문 1에 입장하세요."),
				Tutorial->MovementLabel, Tutorial->PracticeLabel)
			: bIntro1Entry ? NSLOCTEXT("RPGFrontend", "CheckIntro1Skills", "입문 1에 필요한 스킬 구성을 확인하세요.")
			: HasCompletedTutorial() ? NSLOCTEXT("RPGFrontend", "AfterTutorial", "다음 단계: 스킬 구성에서 새로 얻은 SP와 습득한 스킬을 확인하세요.")
			: !Progress ? NSLOCTEXT("RPGFrontend", "ProgressRequired", "진행 정보가 확인되면 튜토리얼에 입장할 수 있습니다.")
			: NSLOCTEXT("RPGFrontend", "TutorialNext", "튜토리얼 입장을 누르면 자동으로 이동합니다."));
	}
}
