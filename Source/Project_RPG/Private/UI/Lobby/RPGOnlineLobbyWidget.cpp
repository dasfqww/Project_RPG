#include "UI/Lobby/RPGOnlineLobbyWidget.h"
#include "Chat/RPGPlayerChatWidget.h"
#include "UI/Lobby/RPGCharacterLineupStage.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Image.h"
#include "UI/Lobby/RPGCharacterConfigurationWidget.h"
#include "UI/Lobby/RPGEquipmentGrowthWidget.h"
#include "UI/Narrative/RPGNarrativeDialogueWidget.h"
#include "UI/Lobby/RPGTradeWidget.h"
#include "UI/Lobby/RPGAuctionWidget.h"
#include "UI/Shop/RPGShopWidget.h"
#include "UI/Riding/RPGRidingCollectionWidget.h"
#include "Riding/RPGRidingCollectionSubsystem.h"
#include "Trading/RPGTradeSubsystem.h"
#include "Auction/RPGAuctionSubsystem.h"
#include "Shop/RPGShopSubsystem.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Engine/LocalPlayer.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/RPGConfirmationInput.h"
#include "UI/RPGMenuFocus.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "UI/Lobby/RPGOnlineLobbyLayout.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UI/Lobby/RPGOnlineLobbyDevelopmentProfile.h"
#include "Online/RPGOnlineLobbySubsystem.h"
#include "Online/RPGSteamAuthSubsystem.h"
#include "TimerManager.h"

namespace
{
	bool Same(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
	bool Active(const FString& State)
	{
		return Same(State, TEXT("Waiting")) || Same(State, TEXT("Loading"))
			|| Same(State, TEXT("InProgress")) || Same(State, TEXT("SettlementPending"));
	}
	bool Unfinished(const FRPGDungeonSession& Session)
	{
		return Active(Session.State) || ((!Session.DungeonSessionId.IsEmpty() || !Session.State.IsEmpty())
			&& !Same(Session.State, TEXT("Cleared")) && !Same(Session.State, TEXT("Failed")) && !Same(Session.State, TEXT("Closed")));
	}
	bool ParseDifficulty(const FString& Name, ERPGGameDifficulty& OutDifficulty)
	{
		for (const auto Value : URPGOnlineLobbyWidget::GetDungeonDifficultyOptions())
			if (Same(Name, StaticEnum<ERPGGameDifficulty>()->GetNameStringByValue(static_cast<int64>(Value))))
			{ OutDifficulty = Value; return true; }
		return false;
	}
	FString CharacterOption(const FRPGBackendCharacter& Character)
	{
		return Character.Name;
	}
}

FRPGOnlineLobbyPresentation URPGOnlineLobbyWidget::BuildPresentation(bool bLocalLobby, bool bAuthenticated,
	bool bUIRequest, bool bAuthRequest, bool bSteamRequest, bool bFlowRequest, bool bOwnedSelection,
	const FString& SelectedCharacter, const FRPGDungeonSession& Session, ERPGDungeonClientFlowState FlowState,
	const FString& AdmissionBlockReason)
{
	FRPGOnlineLobbyPresentation View;
	View.bBusy = bUIRequest || bAuthRequest || bSteamRequest || bFlowRequest
		|| FlowState == ERPGDungeonClientFlowState::Connecting || FlowState == ERPGDungeonClientFlowState::ReturningToLobby;
	if (!bLocalLobby || View.bBusy) return View;
	View.bCanLogin = !bAuthenticated;
	View.bCanLoadCharacters = bAuthenticated;
	if (!bAuthenticated) return View;
	const bool bTerminal = Same(Session.State, TEXT("Cleared")) || Same(Session.State, TEXT("Failed")) || Same(Session.State, TEXT("Closed"));
	const bool bActive = Active(Session.State) || (!Session.DungeonSessionId.IsEmpty() && !bTerminal);
	const bool bMember = !Session.DungeonSessionId.IsEmpty() && !SelectedCharacter.IsEmpty()
		&& Session.Members.ContainsByPredicate([&](const FRPGDungeonSessionMember& Member)
			{ return Same(Member.CharacterId, SelectedCharacter); });
	View.bCanSelectCharacter = !bActive;
	View.bCanCreateCharacter = !bActive;
	if (!bOwnedSelection || SelectedCharacter.IsEmpty()) return View;
	View.bCanCreateSession = !bActive;
	View.bCanResume = !bActive || !AdmissionBlockReason.IsEmpty();
	View.bCanRefresh = bMember;
	View.bCanLeave = bMember && Same(Session.State, TEXT("Waiting"));
	// Wait for the backend's server-start acknowledgement, not merely an allocator address.
	View.bCanEnter = AdmissionBlockReason.IsEmpty() && bMember && Same(Session.State, TEXT("InProgress"))
		&& !Session.ServerId.TrimStartAndEnd().IsEmpty() && !Session.ServerAddress.TrimStartAndEnd().IsEmpty();
	return View;
}

bool URPGOnlineLobbyWidget::TryNormalizeCharacterName(const FString& Input, FString& NormalizedName)
{
	NormalizedName = Input.TrimStartAndEnd();
	// Match the backend's post-trim UTF-16 length and Unicode control-character checks.
	bool bContainsControl = false;
	for (TCHAR Character : NormalizedName)
		bContainsControl |= Character < 0x20 || (Character >= 0x7f && Character <= 0x9f);
	if (NormalizedName.Len() < 2 || NormalizedName.Len() > 20 || bContainsControl)
	{
		NormalizedName.Reset();
		return false;
	}
	return true;
}

bool URPGOnlineLobbyWidget::IsDevelopmentUIEnabled()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return FParse::Param(FCommandLine::Get(), TEXT("RPGDevelopmentLogin"))
		&& FParse::Param(FCommandLine::Get(), TEXT("nosteam"));
#endif
}

TArray<ERPGGameDifficulty> URPGOnlineLobbyWidget::GetDungeonDifficultyOptions()
{
	return {ERPGGameDifficulty::Easy, ERPGGameDifficulty::Normal, ERPGGameDifficulty::Hard, ERPGGameDifficulty::Hell};
}

FString URPGOnlineLobbyWidget::GetDisplayedDungeonDifficulty() const
{
	const auto Session = Flow ? Flow->GetCurrentDungeonSession() : FRPGDungeonSession();
	return Unfinished(Session) ? Session.Difficulty : Difficulty;
}

bool URPGOnlineLobbyWidget::HasUnfinishedDungeonSelection() const
{
	return Flow && Unfinished(Flow->GetCurrentDungeonSession());
}

FString URPGOnlineLobbyWidget::GetDisplayedDungeonId() const
{
	return HasUnfinishedDungeonSelection() ? Flow->GetCurrentDungeonSession().DungeonId : DungeonId;
}

bool URPGOnlineLobbyWidget::GetSelectedDungeonDifficulty(ERPGGameDifficulty& OutDifficulty) const
{
	ERPGGameDifficulty Value;
	if (!ParseDifficulty(GetDisplayedDungeonDifficulty(), Value)
		|| (!HasUnfinishedDungeonSelection() && !GetAvailableDungeonDifficultyOptions().Contains(Value))) return false;
	OutDifficulty = Value;
	return true;
}

bool URPGOnlineLobbyWidget::CanSelectDungeonDifficulty() const
{
	FString SelectedId;
	return CanSelectDungeon() && GetSelectedDungeonId(SelectedId);
}

bool URPGOnlineLobbyWidget::SelectDungeonDifficulty(const ERPGGameDifficulty InDifficulty)
{
	if (!CanSelectDungeonDifficulty() || !GetAvailableDungeonDifficultyOptions().Contains(InDifficulty))
	{ RefreshPresentation(); return false; }
	Difficulty = StaticEnum<ERPGGameDifficulty>()->GetNameStringByValue(static_cast<int64>(InDifficulty));
	UIError.Reset();
	RefreshPresentation();
	return true;
}

bool URPGOnlineLobbyWidget::CreateSelectedDungeonSession()
{
	if (!CanSelectDungeonDifficulty()) { RefreshPresentation(); return false; }
	ERPGGameDifficulty Value = ERPGGameDifficulty::Easy;
	FString SelectedId;
	if (!GetSelectedDungeonId(SelectedId) || !GetSelectedDungeonDifficulty(Value))
	{ UIError = TEXT("invalid_dungeon_difficulty"); RefreshPresentation(); return false; }
	UIError.Reset();
	const bool bStarted = Flow->CreateDungeonSession(SelectedId, Difficulty);
	RefreshPresentation();
	return bStarted;
}

void URPGOnlineLobbyWidget::HandleDungeonDifficultySelected(FString Option, ESelectInfo::Type)
{
	if (bUpdatingDifficultyOptions) return;
	ERPGGameDifficulty Value = ERPGGameDifficulty::Easy;
	if (!ParseDifficulty(Option, Value)) { RefreshPresentation(); return; }
	SelectDungeonDifficulty(Value); // rechecks context even for a forced/disabled dispatcher
}

TSharedRef<SWidget> URPGOnlineLobbyWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WidgetTree->RootWidget = Canvas;
		auto* Border = WidgetTree->ConstructWidget<UBorder>();
		PageBackground = Border;
		Border->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Border->SetBrush(FSlateColorBrush(FLinearColor(.012f, .021f, .034f, 1.f)));
		Border->SetPadding(FMargin(30.f, 24.f));
		auto* PanelSlot = Canvas->AddChildToCanvas(Border);
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		PanelSlot->SetOffsets(FMargin(0.f));
		auto* Page = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OnlineLobbyPage"));
		// Constrain the reading width, leaving the stage itself full-bleed.
		auto* PageWidth = WidgetTree->ConstructWidget<USizeBox>();
		PageWidth->SetWidthOverride(1228.f);
		PageWidth->SetContent(Page);
		Border->SetHorizontalAlignment(HAlign_Center);
		Border->SetContent(PageWidth);
		auto* Header = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OnlineLobbyPinnedHeader"));
		Page->AddChildToVerticalBox(Header);
		TitleText = RPGOnlineLobbyLayout::Text(*WidgetTree, *Header, TEXT("OnlineLobbyTitle"), NSLOCTEXT("RPGOnlineLobby", "GameTitle", "PROJECT RPG"), 26);
		StatusText = RPGOnlineLobbyLayout::Text(*WidgetTree, *Header, TEXT("OnlineLobbyStatus"), FText::GetEmpty());
		BuildServiceStatusContent(*Header);
		NextStepText = RPGOnlineLobbyLayout::Text(*WidgetTree, *Header, TEXT("OnlineLobbyNextStep"), FText::GetEmpty());
		NextStepText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .84f, .48f)));
		auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("OnlineLobbyContentScroll"));
		PageScroll = Scroll;
		const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
		if (Lobby && Lobby->IsCharacterSelectionController(GetOwningPlayer()))
		{
			// Leave room for sign-out when a longer status or service notice wraps.
			CastChecked<UVerticalBoxSlot>(Header->Slot)->SetPadding(FMargin(0.f, 0.f, 172.f, 0.f));
			RosterSpacer = WidgetTree->ConstructWidget<USpacer>();
			RosterSpacer->SetVisibility(ESlateVisibility::Collapsed);
			Page->AddChildToVerticalBox(RosterSpacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		Scroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
		Scroll->SetNavigationDestination(EDescendantScrollDestination::IntoView);
		Scroll->SetScrollbarPadding(FMargin(8.f, 0.f, 0.f, 0.f));
		Page->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Sections = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OnlineLobbySections"));
		Scroll->AddChild(Sections);
		auto* LoginWidth = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("OnlineLobbyLoginWidth"));
		LoginWidth->SetMaxDesiredWidth(770.f);
		Sections->AddChildToVerticalBox(LoginWidth)->SetHorizontalAlignment(HAlign_Center);
		LoginContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OnlineLobbyLoginContent"));
		LoginWidth->SetContent(LoginContent);
		TitleImage = BuildLineupImage(*LoginContent, false);
		LobbyContent = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OnlineLobbyAuthenticatedContent"));
		LobbyContent->SetVisibility(ESlateVisibility::Collapsed);
		auto* Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *LoginContent, TEXT("OnlineLobbyLoginSection"), NSLOCTEXT("RPGOnlineLobby", "LoginSection", "모험을 시작하세요"));
		// Rows changes between sections; these helpers are used synchronously only.
		auto AddText = [this, &Rows](const FName Name, const FText& Label)
		{
			return RPGOnlineLobbyLayout::Text(*WidgetTree, *Rows, Name, Label);
		};
		auto AddInput = [this, &Rows](const FName Name, const FText& Hint)
		{
			return RPGOnlineLobbyLayout::Input(*WidgetTree, *Rows, Name, Hint);
		};
		auto AddAction = [this, &Rows](const FName Name, const FText& Label)
		{
			auto* Button = RPGOnlineLobbyLayout::Action(*WidgetTree, *Rows, Name, Label);
			Buttons.Add(Name, Button);
			ActionUnavailableTexts.Add(Name, RPGOnlineLobbyLayout::UnavailableReason(*WidgetTree, *Rows, Name));
			return Button;
		};
		const bool bDevelopment = IsDevelopmentUIEnabled();
		if (!bDevelopment) LoginHintText = AddText(TEXT("OnlineLobbyLoginHint"), FText::GetEmpty());
		AddAction(TEXT("LoginSteamButton"), NSLOCTEXT("RPGOnlineLobby", "SteamStart", "Steam으로 시작"));
		if (bDevelopment)
		{
			Rows->GetParent()->SetVisibility(ESlateVisibility::Collapsed);
			Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *LoginContent, TEXT("OnlineLobbyDevelopmentLoginSection"), NSLOCTEXT("RPGOnlineLobby", "DevelopmentLoginSection", "개발 전용 로그인"));
			LoginHintText = AddText(TEXT("OnlineLobbyLoginHint"), FText::GetEmpty());
			DevelopmentSteamId = AddInput(TEXT("DevelopmentSteamId"), NSLOCTEXT("RPGOnlineLobby", "DevId", "테스트용 SteamID"));
			AddAction(TEXT("LoginDevelopmentButton"), NSLOCTEXT("RPGOnlineLobby", "DevLogin", "개발 백엔드 로그인"));
		}
		BuildCharacterContent(*Sections);
		auto* PageSections = Sections;
		Sections->AddChildToVerticalBox(LobbyContent);
		Sections = LobbyContent;
		auto* Overview = RPGOnlineLobbyLayout::Columns(*WidgetTree, *Sections, TEXT("LobbyOverview"));
		auto* Character = RPGOnlineLobbyLayout::Column(*WidgetTree, *Overview, 592.f);
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Character, TEXT("OnlineLobbySelectedCharacterSection"), NSLOCTEXT("RPGOnlineLobby", "SelectedCharacterSection", "플레이 중인 캐릭터"), true);
		PreparationCharacterText = AddText(TEXT("OnlineLobbyPreparationCharacter"), FText::GetEmpty());
		if (bTownChannelsEnabled || FParse::Param(FCommandLine::Get(), TEXT("RPGTownChannels")))
		{
			auto* Destination = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("TownDestination"));
			Destination->AddOption(NSLOCTEXT("RPGOnlineLobby", "TownDestination", "마을").ToString());
			Destination->AddOption(NSLOCTEXT("RPGOnlineLobby", "BellmarketDestination", "벨마켓").ToString());
			Destination->AddOption(NSLOCTEXT("RPGOnlineLobby", "CrownwardDestination", "왕도").ToString());
			Destination->SetSelectedIndex(0);
			RPGOnlineLobbyLayout::Control(*WidgetTree, *Rows, *Destination);
			AddAction(TEXT("EnterTownButton"), NSLOCTEXT("RPGOnlineLobby", "EnterRegion", "선택한 지역 입장"));
		}
		AddAction(TEXT("ChangeCharacterButton"), NSLOCTEXT("RPGOnlineLobby", "ChangeCharacter", "캐릭터 선택으로 돌아가기"));
		if (auto* Chat = CreateWidget<URPGPlayerChatWidget>(GetOwningPlayer()))
		{
			auto* ChatColumn = RPGOnlineLobbyLayout::Column(*WidgetTree, *Overview, 592.f);
			RPGOnlineLobbyLayout::Section(*WidgetTree, *ChatColumn, TEXT("LobbyChatSection"), FText::GetEmpty(), true)
				->AddChildToVerticalBox(Chat);
		}
		BuildMenuContent(*Sections);
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Sections, TEXT("OnlineLobbyConfigurationSection"), NSLOCTEXT("RPGOnlineLobby", "ConfigurationSection", "스킬 구성"));
		ConfigurationSection = Rows->GetParent();
		ConfigurationPanel = WidgetTree->ConstructWidget<URPGCharacterConfigurationWidget>(URPGCharacterConfigurationWidget::StaticClass(), TEXT("CharacterConfiguration"));
		ConfigurationPanel->SetOwningPlayer(GetOwningPlayer());
		ConfigurationPanel->SetLobby(this);
		Rows->AddChildToVerticalBox(ConfigurationPanel);
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Sections, TEXT("OnlineLobbyEquipmentSection"), NSLOCTEXT("RPGOnlineLobby", "EquipmentSection", "장비 성장 · 제작"));
		EquipmentSection = Rows->GetParent();
		EquipmentPanel = WidgetTree->ConstructWidget<URPGEquipmentGrowthWidget>(URPGEquipmentGrowthWidget::StaticClass(), TEXT("EquipmentGrowth"));
		EquipmentPanel->SetOwningPlayer(GetOwningPlayer());
		EquipmentPanel->SetLobby(this);
		Rows->AddChildToVerticalBox(EquipmentPanel);
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Sections, TEXT("OnlineLobbyDungeonSection"), NSLOCTEXT("RPGOnlineLobby", "DungeonSection", "던전 · 파티 준비"));
		DungeonSection = Rows->GetParent();
		SessionText = AddText(TEXT("OnlineLobbySession"), FText::GetEmpty());
		PartyRosterHeader = AddText(TEXT("OnlineLobbyPartyRosterHeader"), FText::GetEmpty());
		PartyRosterText = AddText(TEXT("OnlineLobbyPartyRoster"), FText::GetEmpty());
		PartyRosterHeader->SetVisibility(ESlateVisibility::Collapsed);
		PartyRosterText->SetVisibility(ESlateVisibility::Collapsed);
		PartyRosterText->SetToolTipText(NSLOCTEXT("RPGOnlineLobby", "PartyRosterHint", "서버가 조회한 파티 구성입니다. 이름을 모르는 파티원은 캐릭터 식별자로 표시하며, 접속 상태나 준비 완료를 뜻하지 않습니다."));
		DungeonSelectionText = AddText(TEXT("DungeonSelection"), FText::GetEmpty());
		DungeonsBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("DungeonSelectionOptions"));
		RPGOnlineLobbyLayout::Control(*WidgetTree, *Rows, *DungeonsBox);
		DifficultyBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("DungeonDifficulty"));
		for (const auto Value : GetDungeonDifficultyOptions())
			DifficultyBox->AddOption(StaticEnum<ERPGGameDifficulty>()->GetNameStringByValue(static_cast<int64>(Value)));
		RPGOnlineLobbyLayout::Control(*WidgetTree, *Rows, *DifficultyBox);
		AddAction(TEXT("CreateDungeonSessionButton"), NSLOCTEXT("RPGOnlineLobby", "CreateSession", "던전 세션 생성"));
		AddAction(TEXT("ResumeDungeonSessionButton"), NSLOCTEXT("RPGOnlineLobby", "ResumeSession", "진행 중인 세션 복원"));
		AddAction(TEXT("RefreshDungeonSessionButton"), NSLOCTEXT("RPGOnlineLobby", "RefreshSession", "파티 / 서버 준비 새로고침"));
		AddAction(TEXT("EnterDungeonButton"), NSLOCTEXT("RPGOnlineLobby", "EnterDungeon", "준비된 던전 입장"));
		AddAction(TEXT("LeaveDungeonSessionButton"), NSLOCTEXT("RPGOnlineLobby", "LeaveSession", "대기 중인 세션 나가기"));
		AddAction(TEXT("RequestDungeonDepartureButton"), NSLOCTEXT("RPGOnlineLobby", "RequestDeparture", "파티 출발 요청 (방장)"));
		AddAction(TEXT("CancelDungeonDepartureButton"), NSLOCTEXT("RPGOnlineLobby", "CancelDeparture", "출발 요청 취소 (방장)"));
		AddAction(TEXT("RetryDungeonDepartureButton"), NSLOCTEXT("RPGOnlineLobby", "RetryDeparture", "출발 / 취소 결과 재확인"));
		AddAction(TEXT("AbandonDungeonSessionButton"), NSLOCTEXT("RPGOnlineLobby", "AbandonSession", "던전 포기 / 포기 결과 재확인 (개발 테스트)"));
		AbandonmentConfirmation = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DungeonAbandonmentConfirmation"));
		Rows->AddChildToVerticalBox(AbandonmentConfirmation);
		AbandonmentConfirmation->SetVisibility(ESlateVisibility::Collapsed);
		auto* Warning = RPGOnlineLobbyLayout::Text(*WidgetTree, *AbandonmentConfirmation, TEXT("DungeonAbandonmentWarning"), NSLOCTEXT("RPGOnlineLobby", "AbandonmentWarning", "이 캐릭터만 던전을 포기하며 이번 던전 보상에서 제외됩니다. 남은 파티는 계속 진행합니다. 서버가 정산을 시작했다면 포기할 수 없습니다. 응답을 받지 못했을 때는 같은 요청으로 결과를 재확인합니다. 정말 포기하시겠습니까?"));
		Warning->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .74f, .57f)));
		auto AddConfirmationAction = [this](FName Name, FText Label)
		{
			Buttons.Add(Name, RPGOnlineLobbyLayout::Action(*WidgetTree, *AbandonmentConfirmation, Name, Label));
			ActionUnavailableTexts.Add(Name, RPGOnlineLobbyLayout::UnavailableReason(*WidgetTree, *AbandonmentConfirmation, Name));
		};
		AddConfirmationAction(TEXT("ConfirmDungeonAbandonmentButton"), NSLOCTEXT("RPGOnlineLobby", "ConfirmAbandonment", "보상 제외에 동의하고 포기 / 결과 재확인"));
		AddConfirmationAction(TEXT("CancelDungeonAbandonmentButton"), NSLOCTEXT("RPGOnlineLobby", "CancelAbandonment", "취소 — 새 포기 요청을 보내지 않음"));
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Sections, TEXT("OnlineLobbySteamSection"), NSLOCTEXT("RPGOnlineLobby", "SteamParty", "Steam 파티"));
		SteamSection = Rows->GetParent();
		AddText(TEXT("SteamPartyLabel"), NSLOCTEXT("RPGOnlineLobby", "SteamPartyHint", "친구 초대와 파티 검색을 이용하세요. 던전 입장은 서버 준비와 멤버십 확인 후 가능합니다."));
		AddAction(TEXT("CreateSteamPartyButton"), NSLOCTEXT("RPGOnlineLobby", "CreateParty", "현재 세션의 Steam 파티 생성"));
		AddAction(TEXT("FindSteamPartiesButton"), NSLOCTEXT("RPGOnlineLobby", "FindParties", "Steam 파티 찾기"));
		PartiesBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("FoundSteamParties"));
		RPGOnlineLobbyLayout::Control(*WidgetTree, *Rows, *PartiesBox);
		AddAction(TEXT("JoinSteamPartyButton"), NSLOCTEXT("RPGOnlineLobby", "JoinParty", "선택한 Steam 파티 참가"));
		AddAction(TEXT("AcceptSteamInviteButton"), NSLOCTEXT("RPGOnlineLobby", "AcceptInvite", "받은 Steam 초대 참가"));
		AddAction(TEXT("InviteSteamFriendsButton"), NSLOCTEXT("RPGOnlineLobby", "InviteFriends", "Steam 오버레이에서 친구 초대"));
		AddAction(TEXT("LoadSteamFriendsButton"), NSLOCTEXT("RPGOnlineLobby", "LoadSteamFriends", "Steam 친구 목록 새로고침"));
		SteamFriendsStatus = AddText(TEXT("SteamFriendsStatus"), FText::GetEmpty());
		SteamFriendsBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("SteamFriendsList"));
		SteamFriendsBox->SetMaxListHeight(320.f);
		RPGOnlineLobbyLayout::Control(*WidgetTree, *Rows, *SteamFriendsBox);
		AddAction(TEXT("InviteSelectedSteamFriendButton"), NSLOCTEXT("RPGOnlineLobby", "InviteSelectedFriend", "선택한 친구에게 파티 초대 보내기"));
		AddAction(TEXT("PublishSteamServerButton"), NSLOCTEXT("RPGOnlineLobby", "PublishServer", "준비된 서버 정보를 파티에 게시"));
		AddAction(TEXT("LeaveSteamPartyButton"), NSLOCTEXT("RPGOnlineLobby", "LeaveParty", "Steam 파티 나가기"));
		if (IsDevelopmentUIEnabled())
		{
			Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *Sections, TEXT("OnlineLobbyDevelopmentSessionSection"), NSLOCTEXT("RPGOnlineLobby", "DevelopmentSessionSection", "개발 전용 세션 참가"));
			DevelopmentSessionSection = Rows->GetParent();
			DevelopmentSessionId = AddInput(TEXT("DevelopmentSessionId"), NSLOCTEXT("RPGOnlineLobby", "DevSession", "개발용 파티 세션 GUID"));
			AddAction(TEXT("JoinDevelopmentSessionButton"), NSLOCTEXT("RPGOnlineLobby", "DevJoin", "개발용 대기 세션 참가"));
		}
		// Account recovery must stay reachable across authentication and page changes.
		auto* AccountParent = PageSections;
		if (RosterSpacer)
		{
			AccountParent = WidgetTree->ConstructWidget<UVerticalBox>();
			auto* AccountSlot = Canvas->AddChildToCanvas(AccountParent);
			AccountSlot->SetAnchors(FAnchors(1.f, 0.f));
			AccountSlot->SetAlignment(FVector2D(1, 0));
			AccountSlot->SetOffsets(FMargin(-30.f, 24.f, 0, 0));
			AccountSlot->SetAutoSize(true);
		}
		Rows = RPGOnlineLobbyLayout::Section(*WidgetTree, *AccountParent, TEXT("OnlineLobbyAccountSection"), FText::GetEmpty());
		AccountSection = Rows->GetParent();
		auto* AccountCard = CastChecked<UBorder>(AccountSection.Get());
		AccountCard->SetPadding(FMargin(0.f));
		AccountCard->SetBrush(FSlateColorBrush(FLinearColor::Transparent));
		CastChecked<UVerticalBoxSlot>(AccountCard->Slot)->SetHorizontalAlignment(HAlign_Right);
		auto* Logout = AddAction(TEXT("LogoutBackendButton"), NSLOCTEXT("RPGOnlineLobby", "Logout", "로그아웃"));
		CastChecked<USizeBox>(Logout->GetParent())->SetWidthOverride(148.f);
		ActionUnavailableTexts.FindChecked(TEXT("LogoutBackendButton"))->SetWrapTextAt(148.f);
	}
	return Super::RebuildWidget();
}

void URPGOnlineLobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RPGConfirmationInput::ConfigureNavigation(Buttons.FindRef(TEXT("ConfirmDungeonAbandonmentButton")),
		Buttons.FindRef(TEXT("CancelDungeonAbandonmentButton")));
	SetIsFocusable(true);
	UGameInstance* GI = GetGameInstance();
	Web = GI ? GI->GetSubsystem<UHttpWebManager>() : nullptr;
	Auth = GI ? GI->GetSubsystem<URPGSteamAuthSubsystem>() : nullptr;
	Flow = GI ? GI->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	Steam = GI ? GI->GetSubsystem<URPGSteamLobbySubsystem>() : nullptr;
#define BIND_ACTION(Name, Method) if (auto* Button = Buttons.FindRef(TEXT(Name)).Get()) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Method)
	BIND_ACTION("StartTutorialButton", StartTutorial);
	BIND_ACTION("EnterTownButton", EnterTown);
	BIND_ACTION("ReloadTutorialProgressButton", ReloadTutorialProgress);
	BIND_ACTION("OpenSkillMenuButton", OpenSkillMenu);
	BIND_ACTION("OpenEquipmentMenuButton", OpenEquipmentMenu);
	BIND_ACTION("OpenTradeMenuButton", OpenTradeMenu);
	BIND_ACTION("OpenAuctionMenuButton", OpenAuctionMenu);
	BIND_ACTION("OpenShopMenuButton", OpenShopMenu);
	BIND_ACTION("OpenRidingCollectionButton", OpenRidingCollection);
	BIND_ACTION("OpenQuestJournalButton", OpenQuestJournal);
	BIND_ACTION("OpenStoryMenuButton", OpenStoryMenu);
	BIND_ACTION("OpenDungeonMenuButton", OpenDungeonMenu);
	BIND_ACTION("CloseLobbyDetailsButton", CloseLobbyDetails);
	BIND_ACTION("LoginSteamButton", LoginSteam);
	BIND_ACTION("LoginDevelopmentButton", LoginDevelopment);
	BIND_ACTION("LogoutBackendButton", LogoutBackend);
	BIND_ACTION("OpenCharacterCreationButton", OpenCharacterCreation);
	BIND_ACTION("CloseCharacterCreationButton", CloseCharacterCreation);
	BIND_ACTION("TurnCreationPreviewLeft", TurnCreationPreviewLeft);
	BIND_ACTION("TurnCreationPreviewRight", TurnCreationPreviewRight);
	BIND_ACTION("PreviousCharacterPage", PreviousCharacterPage);
	BIND_ACTION("NextCharacterPage", NextCharacterPage);
	BIND_ACTION("ReloadCharactersButton", ReloadCharacters);
	BIND_ACTION("CreateCharacterButton", CreateCharacter);
	BIND_ACTION("ReloadCreationOptionsButton", ReloadCreationOptions);
	BIND_ACTION("ContinueWithCharacterButton", ContinueWithCharacter);
	BIND_ACTION("CustomizeCharacterButton", CustomizeCharacter);
	BIND_ACTION("ChangeCharacterButton", ChangeCharacter);
	BIND_ACTION("CreateDungeonSessionButton", CreateSession);
	BIND_ACTION("ResumeDungeonSessionButton", ResumeSession);
	BIND_ACTION("RefreshDungeonSessionButton", RefreshSession);
	BIND_ACTION("EnterDungeonButton", EnterDungeon);
	BIND_ACTION("LeaveDungeonSessionButton", LeaveSession);
	BIND_ACTION("RequestDungeonDepartureButton", RequestDeparture);
	BIND_ACTION("CancelDungeonDepartureButton", CancelDeparture);
	BIND_ACTION("RetryDungeonDepartureButton", RetryDeparture);
	BIND_ACTION("AbandonDungeonSessionButton", OpenAbandonmentConfirmation);
	BIND_ACTION("ConfirmDungeonAbandonmentButton", ConfirmAbandonment);
	BIND_ACTION("CancelDungeonAbandonmentButton", CancelAbandonment);
	BIND_ACTION("CreateSteamPartyButton", CreateSteamParty);
	BIND_ACTION("FindSteamPartiesButton", FindSteamParties);
	BIND_ACTION("JoinSteamPartyButton", JoinSteamParty);
	BIND_ACTION("AcceptSteamInviteButton", AcceptSteamInvite);
	BIND_ACTION("InviteSteamFriendsButton", InviteSteamFriends);
	BIND_ACTION("LoadSteamFriendsButton", LoadSteamFriends);
	BIND_ACTION("InviteSelectedSteamFriendButton", InviteSelectedSteamFriend);
	BIND_ACTION("PublishSteamServerButton", PublishSteamServer);
	BIND_ACTION("LeaveSteamPartyButton", LeaveSteamParty);
	BIND_ACTION("JoinDevelopmentSessionButton", JoinDevelopmentSession);
#undef BIND_ACTION
	if (LineupSlotButtons.Num() == ARPGCharacterLineupStage::SlotCount)
	{
		LineupSlotButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot0);
		LineupSlotButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot1);
		LineupSlotButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot2);
		LineupSlotButtons[3]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot3);
		LineupSlotButtons[4]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot4);
		LineupSlotButtons[5]->OnClicked.AddUniqueDynamic(this, &ThisClass::ActivateCharacterSlot5);
	}
	if (CharactersBox) CharactersBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::SelectCharacter);
	if (CreationClassBox) CreationClassBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleCreationClassSelected);
	if (DifficultyBox) DifficultyBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleDungeonDifficultySelected);
	if (DungeonsBox) DungeonsBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleDungeonSelected);
	if (SteamFriendsBox) SteamFriendsBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleSteamFriendSelected);
	if (Auth) Auth->OnLoginCompleted.AddUniqueDynamic(this, &ThisClass::HandleLogin);
	if (auto* Lobby = GI ? GI->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr)
		Lobby->OnLogoutCompleted.AddUniqueDynamic(this, &ThisClass::HandleLogout);
	if (Web)
	{
		Web->OnCharactersLoaded.AddUniqueDynamic(this, &ThisClass::HandleCharacters);
		Web->OnCharacterCreated.AddUniqueDynamic(this, &ThisClass::HandleCharacterCreated);
		Web->OnCharacterCreationOptionsLoaded.AddUniqueDynamic(this, &ThisClass::HandleCreationOptions);
	}
	if (Flow)
	{
		Flow->OnFlowStateChanged.AddUniqueDynamic(this, &ThisClass::HandleFlow);
		Flow->OnDungeonSessionChanged.AddUniqueDynamic(this, &ThisClass::HandleSession);
	}
	if (Steam)
	{
		Steam->OnLobbyStateChanged.AddUniqueDynamic(this, &ThisClass::HandleSteamState);
		Steam->OnLobbyChanged.AddUniqueDynamic(this, &ThisClass::HandleSteamLobby);
		Steam->OnPartyInviteAccepted.AddUniqueDynamic(this, &ThisClass::HandleSteamLobby);
		Steam->OnLobbySearchCompleted.AddUniqueDynamic(this, &ThisClass::HandleSteamSearch);
	}
	const auto* Lobby = GI ? GI->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	bPreparationOpen = Flow && !Flow->GetSelectedCharacterId().IsEmpty()
		&& !(Lobby && Lobby->IsCharacterSelectionController(GetOwningPlayer()));
	PollUntil = FPlatformTime::Seconds() + 120.0;
	if (GetWorld()) GetWorld()->GetTimerManager().SetTimer(PollTimer, this, &ThisClass::PollSession, 2.f, true);
	LoadDungeonDefinitions();
	BindServiceStatus();
	// Arrival may overlap the queued abandonment POST. Retain this initial GET
	// until existing local-lobby/authentication/busy guards allow it.
	bInitialCharacterLoadPending = true;
	RefreshPresentation();
	BeginCharacterLoad();
	BeginCreationOptionsLoad();
}

void URPGOnlineLobbyWidget::NativeDestruct()
{
	if (TownAdmissionRequest)
	{
		TownAdmissionRequest->OnProcessRequestComplete().Unbind();
		TownAdmissionRequest->CancelRequest();
		TownAdmissionRequest.Reset();
	}
	if (LineupStage) LineupStage->Destroy();
	LineupStage = nullptr;
	if (LineupImage) LineupImage->SetBrush(FSlateBrush());
	if (CreationPortrait) CreationPortrait->SetBrush(FSlateBrush());
	if (TitleImage) TitleImage->SetBrush(FSlateBrush());
	UnbindServiceStatus();
	if (NarrativePanel) NarrativePanel->CloseScreen();
	if (TradePanel) { TradePanel->OnClosed.RemoveAll(this); TradePanel->CloseScreen(); }
	TradePanel = nullptr;
	if (AuctionPanel) { AuctionPanel->OnClosed.RemoveAll(this); AuctionPanel->CloseScreen(); }
	AuctionPanel = nullptr;
	if (ShopPanel) { ShopPanel->OnClosed.RemoveAll(this); ShopPanel->CloseScreen(); }
	ShopPanel = nullptr;
	if (RidingCollectionPanel) { RidingCollectionPanel->OnClosed.RemoveAll(this); RidingCollectionPanel->CloseScreen(); }
	RidingCollectionPanel = nullptr;
	if (auto* Owner = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr) Owner->ReleaseReader();
	NarrativePanel = nullptr;
	bTutorialEntryActive = bTutorialResolvingSession = false;
	TutorialAccount.Reset(); TutorialCharacter.Reset(); TutorialDungeonId.Reset();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PollTimer);
	for (const auto& Pair : Buttons) if (Pair.Value) Pair.Value->OnClicked.RemoveAll(this);
	for (const auto& SlotButton : LineupSlotButtons) SlotButton->OnClicked.RemoveAll(this);
	if (CharactersBox) CharactersBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::SelectCharacter);
	if (CreationClassBox) CreationClassBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleCreationClassSelected);
	if (DifficultyBox) DifficultyBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleDungeonDifficultySelected);
	if (DungeonsBox) DungeonsBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleDungeonSelected);
	if (SteamFriendsBox) SteamFriendsBox->OnSelectionChanged.RemoveDynamic(this, &ThisClass::HandleSteamFriendSelected);
	ResetSteamFriends();
	if (Auth) Auth->OnLoginCompleted.RemoveDynamic(this, &ThisClass::HandleLogin);
	if (auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr)
		Lobby->OnLogoutCompleted.RemoveDynamic(this, &ThisClass::HandleLogout);
	if (Web)
	{
		Web->OnCharactersLoaded.RemoveDynamic(this, &ThisClass::HandleCharacters);
		Web->OnCharacterCreated.RemoveDynamic(this, &ThisClass::HandleCharacterCreated);
		Web->OnCharacterCreationOptionsLoaded.RemoveDynamic(this, &ThisClass::HandleCreationOptions);
	}
	if (Flow)
	{
		Flow->OnFlowStateChanged.RemoveDynamic(this, &ThisClass::HandleFlow);
		Flow->OnDungeonSessionChanged.RemoveDynamic(this, &ThisClass::HandleSession);
	}
	if (Steam)
	{
		Steam->OnLobbyStateChanged.RemoveDynamic(this, &ThisClass::HandleSteamState);
		Steam->OnLobbyChanged.RemoveDynamic(this, &ThisClass::HandleSteamLobby);
		Steam->OnPartyInviteAccepted.RemoveDynamic(this, &ThisClass::HandleSteamLobby);
		Steam->OnLobbySearchCompleted.RemoveDynamic(this, &ThisClass::HandleSteamSearch);
	}
	Web = nullptr; Auth = nullptr; Flow = nullptr; Steam = nullptr;
	if (EquipmentPanel) EquipmentPanel->SetLobby(nullptr);
	CloseAbandonmentConfirmation();
	bLoadingCharacters = false; bInitialCharacterLoadPending = false;
	bCreatingCharacter = false; bCharacterCreationOpen = false; bLoggingIn = false; bLoggingOut = false;
	bLoadingCreationOptions = false;
	Super::NativeDestruct();
}

bool URPGOnlineLobbyWidget::HasOwnedSelection() const
{
	return Flow && OwnedCharacters.ContainsByPredicate([this](const FRPGBackendCharacter& Character)
		{ return Same(Character.CharacterId, Flow->GetSelectedCharacterId()); });
}

bool URPGOnlineLobbyWidget::IsFrontendRequestInFlight() const
{
    auto* Riding = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr;
	const auto* Narrative = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
	auto* Trades = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGTradeSubsystem>() : nullptr;
	auto* Auctions = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGAuctionSubsystem>() : nullptr;
	auto* Shop = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGShopSubsystem>() : nullptr;
	return TownAdmissionRequest.IsValid() || bLoadingCharacters || bCreatingCharacter || bLoggingIn || bLoggingOut || bAbandonmentConfirmationOpen
        || (Riding && Riding->BlocksTransitions())
		|| (Trades && Trades->BlocksTransitions())
		|| (Auctions && Auctions->BlocksTransitions())
		|| (Shop && Shop->BlocksTransitions())
		|| (Narrative && (Narrative->IsBusy() || Narrative->HasPendingChoice()))
		|| (Web && Web->IsPlayerProgressionRequestInFlight())
		|| (ConfigurationPanel && (ConfigurationPanel->IsRequestInFlight() || ConfigurationPanel->HasUnresolvedSave()))
		|| (EquipmentPanel && (EquipmentPanel->IsBusy() || EquipmentPanel->HasUnresolvedCommand()));
}

bool URPGOnlineLobbyWidget::CanUseCharacterConfiguration(bool bEdit, bool bRetry) const
{
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	if (!Web || !Auth || !Flow || !Steam || !Lobby || !Lobby->IsLobbyController(GetOwningPlayer())
		|| !Web->HasAccessToken() || !HasOwnedSelection() || bLoadingCharacters || bCreatingCharacter || bLoggingIn
		|| bLoggingOut || bAbandonmentConfirmationOpen || Auth->IsLoginRequestInFlight() || Steam->IsLobbyRequestInFlight()
		|| Flow->IsRequestInFlight() || Flow->GetFlowState() == ERPGDungeonClientFlowState::Connecting
		|| Flow->GetFlowState() == ERPGDungeonClientFlowState::ReturningToLobby) return false;
	// Reading/replaying a prior command does not authorize a new configuration change.
	if (bEdit && EquipmentPanel && (EquipmentPanel->IsBusy() || EquipmentPanel->HasUnresolvedCommand())) return false;
	return !bEdit || bRetry || (!HasUnfinishedDungeonSelection() && !Steam->IsInPartyLobby()
		&& !Flow->HasUnresolvedDungeonAbandonment() && !Flow->HasUnresolvedDeparture() && !Flow->HasDepartureRecoveryError());
}

bool URPGOnlineLobbyWidget::CanUseEquipmentGrowth(bool bWrite, bool bRetry) const
{
	bool bAllowed = false;
	GetEquipmentGrowthUnavailableReason(bWrite, bRetry, &bAllowed);
	return bAllowed;
}

FText URPGOnlineLobbyWidget::GetEquipmentGrowthUnavailableReason(bool bWrite, bool bRetry, bool* OutAllowed) const
{
	FRPGEquipmentGrowthAccess Access;
	Access.bHome = bPreparationOpen;
	Access.bTutorialActive = bTutorialEntryActive;
	Access.bContextReady = CanUseCharacterConfiguration(false, false);
	if (Access.bContextReady)
	{
		Access.bProgressionBusy = Web->IsPlayerProgressionRequestInFlight();
		Access.bConfigurationBusy = ConfigurationPanel && ConfigurationPanel->IsRequestInFlight();
		Access.bConfigurationUnresolved = ConfigurationPanel && ConfigurationPanel->HasUnresolvedSave();
		Access.bActiveSession = HasUnfinishedDungeonSelection();
		Access.bSteamParty = Steam->IsInPartyLobby();
		Access.bTravelUnresolved = Flow->HasUnresolvedDungeonAbandonment() || Flow->HasUnresolvedDeparture() || Flow->HasDepartureRecoveryError();
		Access.bUnsavedConfiguration = ConfigurationPanel && ConfigurationPanel->HasUnsavedChanges();
	}
	const auto Result = RPGEquipmentGrowthUI::EvaluateAccess(Access, bWrite, bRetry);
	if (OutAllowed) *OutAllowed = Result.bAllowed;
	return Result.Reason;
}

FRPGOnlineLobbyPresentation URPGOnlineLobbyWidget::CurrentPresentation() const
{
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	auto View = BuildPresentation(Web && Auth && Flow && Lobby && Lobby->IsLobbyController(GetOwningPlayer()),
		Web && Web->HasAccessToken(), (Lobby && Lobby->IsFrontendTravelPending())
			|| TownAdmissionRequest.IsValid() || bLoadingCharacters || bCreatingCharacter || bLoggingIn || bLoggingOut || bAbandonmentConfirmationOpen
			|| (Web && Web->IsPlayerProgressionRequestInFlight()) || (ConfigurationPanel && ConfigurationPanel->IsRequestInFlight())
			|| (EquipmentPanel && EquipmentPanel->IsBusy()),
		Auth && Auth->IsLoginRequestInFlight(), Steam && Steam->IsLobbyRequestInFlight(), Flow && Flow->IsRequestInFlight(),
		HasOwnedSelection(), Flow ? Flow->GetSelectedCharacterId() : FString(),
		Flow ? Flow->GetCurrentDungeonSession() : FRPGDungeonSession(),
		Flow ? Flow->GetFlowState() : ERPGDungeonClientFlowState::Idle,
		Flow ? Flow->GetDungeonAdmissionBlockReason() : FString());
	if (ConfigurationPanel && ConfigurationPanel->HasUnresolvedSave())
	{
		View.bCanSelectCharacter = View.bCanCreateCharacter = View.bCanCreateSession = View.bCanResume = false;
		View.bCanLeave = View.bCanEnter = false;
	}
	if (EquipmentPanel && EquipmentPanel->HasUnresolvedCommand())
	{
		// A lease rejection may need session recovery/leave before an exact retry.
		// Keep those existing escape paths, while preventing new travel or identity changes.
		View.bCanSelectCharacter = View.bCanCreateCharacter = View.bCanCreateSession = View.bCanEnter = false;
	}
	if (Flow && Flow->HasUnresolvedDungeonAbandonment())
	{
		View.bCanSelectCharacter = View.bCanCreateCharacter = View.bCanCreateSession = View.bCanResume = false;
		View.bCanRefresh = View.bCanLeave = View.bCanEnter = false;
	}
	if (Flow && (Flow->HasUnresolvedDeparture() || Flow->HasDepartureRecoveryError()))
	{
		View.bCanCreateSession = View.bCanEnter = false;
		if (Flow->HasUnresolvedDeparture()) View.bCanSelectCharacter = false;
	}
	const auto* Narrative = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
	if (Narrative && (Narrative->IsBusy() || Narrative->HasPendingChoice()))
	{
		View.bCanSelectCharacter = View.bCanCreateSession = View.bCanResume = View.bCanEnter = false;
	}
	auto* Auctions = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGAuctionSubsystem>() : nullptr;
	if (auto* Trades = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGTradeSubsystem>() : nullptr;
		(Trades && Trades->BlocksTransitions()) || (Auctions && Auctions->BlocksTransitions()))
	{
		View.bCanSelectCharacter = View.bCanCreateSession = View.bCanResume = View.bCanEnter = false;
		View.bBusy = true;
	}
    if (auto* Riding = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGRidingCollectionSubsystem>() : nullptr;
        Riding && Riding->BlocksTransitions())
    {
        View.bCanSelectCharacter = View.bCanCreateCharacter = View.bCanCreateSession = View.bCanResume = View.bCanEnter = false;
        View.bBusy = true;
    }
	if (auto* Shop = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGShopSubsystem>() : nullptr;
		Shop && Shop->BlocksTransitions())
	{
		View.bCanSelectCharacter = View.bCanCreateCharacter = View.bCanCreateSession = View.bCanResume = View.bCanEnter = false;
		View.bBusy = true;
	}
    if (IsServiceAdmissionBlocked(TEXT("EnterDungeonButton"))) View.bCanLogin = View.bCanCreateSession = View.bCanEnter = false;
	return View;
}

void URPGOnlineLobbyWidget::RefreshPresentation()
{
	RefreshServicePresentation();
	if (ConfigurationPanel) ConfigurationPanel->RefreshContext();
	if (EquipmentPanel) EquipmentPanel->RefreshContext();
	if (bAbandonmentConfirmationOpen && !CanConfirmAbandonment()) CloseAbandonmentConfirmation();
	RefreshEntryPresentation();
	const auto View = CurrentPresentation();
	const auto Session = Flow ? Flow->GetCurrentDungeonSession() : FRPGDungeonSession();
	const bool bParty = Steam && Steam->IsInPartyLobby();
	const bool bValidDifficulty = UpdateDungeonSelectionPresentation();
	const bool bReady = View.bCanLoadCharacters && HasOwnedSelection();
	const int32 PartyIndex = PartiesBox ? PartiesBox->GetSelectedIndex() : INDEX_NONE;
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	using Block = ERPGOnlineLobbyBlockReason;
	using Requirement = FRPGOnlineLobbyActionRequirement;
	const Block CommonReason = !Web || !Auth || !Flow || !Lobby || !Lobby->IsLobbyController(GetOwningPlayer())
		? Block::Unavailable : bAbandonmentConfirmationOpen ? Block::ConfirmationOpen
		: View.bBusy || (ConfigurationPanel && ConfigurationPanel->HasUnresolvedSave())
			|| (EquipmentPanel && EquipmentPanel->HasUnresolvedCommand()) ? Block::Busy : Block::None;
	const Requirement Authenticated{Web && Web->HasAccessToken(), Web && !Web->GetAuthenticatedSteamId().IsEmpty()
		? Block::ReauthenticationRequired : Block::LoginRequired};
	const Requirement Owned{HasOwnedSelection(), Block::CharacterRequired};
	const Requirement NoActive{!HasUnfinishedDungeonSelection(), Block::ActiveSession};
	const Requirement Member{Flow && !Session.DungeonSessionId.IsEmpty() && !Flow->GetSelectedCharacterId().IsEmpty()
		&& Session.Members.ContainsByPredicate([this](const FRPGDungeonSessionMember& Entry)
			{ return Same(Entry.CharacterId, Flow->GetSelectedCharacterId()); }), Block::MemberSessionRequired};
	const Requirement Waiting{Same(Session.State, TEXT("Waiting")), Block::WaitingRequired};
	const Requirement Protocol{!Session.LeaderCharacterId.IsEmpty() && Session.LobbyRevision >= 1, Block::LobbyProtocolRequired};
	const Requirement Leader{Flow && Same(Session.LeaderCharacterId, Flow->GetSelectedCharacterId()), Block::LeaderRequired};
	const Requirement NoParty{!bParty, Block::SteamPartyActive};
	const Requirement Party{bParty, Block::SteamPartyRequired};
	const Requirement NoAbandonment{!Flow || !Flow->HasUnresolvedDungeonAbandonment(), Block::AbandonmentUnconfirmed};
	const bool bDepartureUncertain = Flow && Flow->HasUnresolvedDeparture();
	const Requirement NoPendingDeparture{!bDepartureUncertain, Block::DepartureUnconfirmed};
	const Requirement DepartureStorage{!Flow || !Flow->HasDepartureRecoveryError(), Block::DepartureStorageBlocked};
	for (const auto& Pair : Buttons)
		if (Pair.Value)
		{
			Pair.Value->SetIsEnabled(false);
			ActionBlockReasons.Add(Pair.Key, FRPGOnlineLobbyActionAvailability::Explain(false, CommonReason));
		}
	// The original enabled predicates remain the source of truth. Requirements
	// only explain a disabled result and never enable an action or send a request.
	auto Enable = [this, CommonReason](const FName Name, bool bEnabled,
		std::initializer_list<Requirement> Requirements = {})
	{
		if (auto* Button = Buttons.FindRef(Name).Get())
		{
			const bool bDraining = IsServiceAdmissionBlocked(Name);
			Button->SetIsEnabled(bEnabled && !bDraining);
			ActionBlockReasons.Add(Name, bDraining ? Block::ServiceDraining : FRPGOnlineLobbyActionAvailability::Explain(bEnabled, CommonReason, Requirements));
		}
	};
	const bool bSteamEnabled = !FParse::Param(FCommandLine::Get(), TEXT("nosteam"));
	Enable(TEXT("LoginSteamButton"), View.bCanLogin && bSteamEnabled,
		{{!Authenticated.bSatisfied, Block::AlreadyAuthenticated}, {bSteamEnabled, Block::SteamDisabled}});
	Enable(TEXT("LoginDevelopmentButton"), View.bCanLogin && IsDevelopmentUIEnabled(),
		{{IsDevelopmentUIEnabled(), Block::DevelopmentOnly}, {!Authenticated.bSatisfied, Block::AlreadyAuthenticated}});
	Enable(TEXT("LogoutBackendButton"), Lobby && Lobby->CanLogoutFromBackend(GetOwningPlayer()),
		{{Steam != nullptr, Block::Unavailable}, {Web && Web->HasPlayerLogoutCredential(), Block::LogoutCredentialRequired},
		DepartureStorage, NoPendingDeparture, NoAbandonment, NoActive, NoParty});
	Enable(TEXT("ReloadCharactersButton"), View.bCanLoadCharacters, {Authenticated});
	Enable(TEXT("CreateCharacterButton"), bCharacterCreationOpen && PendingCreatedCharacterId.IsEmpty()
		&& View.bCanCreateCharacter && GetSelectedCreationClass(),
		{Authenticated, NoAbandonment, NoActive, {GetSelectedCreationClass() != nullptr, Block::CreationClassRequired}});
	Enable(TEXT("ReloadCreationOptionsButton"), View.bCanCreateCharacter && !bLoadingCreationOptions,
		{Authenticated, NoAbandonment, NoActive});
	Enable(TEXT("ContinueWithCharacterButton"), View.bCanLoadCharacters && HasOwnedSelection() && !bPreparationOpen
		&& !bCharacterCreationOpen,
		{Authenticated, Owned});
	const bool bUnsavedConfiguration = ConfigurationPanel && ConfigurationPanel->HasUnsavedChanges();
	Enable(TEXT("CustomizeCharacterButton"), Lobby && Lobby->IsCharacterSelectionController(GetOwningPlayer())
		&& View.bCanSelectCharacter && HasOwnedSelection() && bHasLoadedCharacterList && !bParty
		&& !bPreparationOpen && !bCharacterCreationOpen && !bUnsavedConfiguration && !IsFrontendRequestInFlight(),
		{Authenticated, Owned, NoActive, NoParty, NoAbandonment, NoPendingDeparture});
	if (auto* TownButton = Buttons.FindRef(TEXT("EnterTownButton")).Get())
	{
		const bool bCanEnter = CanEnterTown();
		TownButton->SetIsEnabled(bCanEnter);
		if (auto* Destination = WidgetTree->FindWidget(TEXT("TownDestination")))
			Destination->SetIsEnabled(bCanEnter);
	}
	Enable(TEXT("ChangeCharacterButton"), bPreparationOpen && View.bCanSelectCharacter && !bParty && !bUnsavedConfiguration && !bTutorialEntryActive,
		{Authenticated, NoAbandonment, NoPendingDeparture, NoActive, NoParty,
		{!bUnsavedConfiguration, Block::UnsavedConfiguration}});
	Enable(TEXT("CreateDungeonSessionButton"), CanSelectDungeonDifficulty() && bValidDifficulty,
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, NoParty, NoActive,
		{bValidDifficulty, Block::DungeonSelectionRequired}});
	Enable(TEXT("ResumeDungeonSessionButton"), View.bCanResume, {Authenticated, Owned, NoAbandonment, NoActive});
	Enable(TEXT("RefreshDungeonSessionButton"), View.bCanRefresh, {Authenticated, Owned, NoAbandonment, Member});
	Enable(TEXT("EnterDungeonButton"), View.bCanEnter,
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, Member,
		{Flow && Flow->GetDungeonAdmissionBlockReason().IsEmpty(), Block::AdmissionBlocked}, {View.bCanEnter, Block::ServerNotReady}});
	Enable(TEXT("LeaveDungeonSessionButton"), View.bCanLeave && !bParty, {Authenticated, Owned, NoAbandonment, Member, NoParty, Waiting});
	const bool bPendingCancel = Flow && Flow->IsPendingDepartureCancellation();
	if (auto* RetryButton = Buttons.FindRef(TEXT("RetryDungeonDepartureButton")).Get())
	{
		if (auto* Label = Cast<UTextBlock>(RetryButton->GetContent()))
			Label->SetText(!bDepartureUncertain ? NSLOCTEXT("RPGOnlineLobby", "RetryDeparture", "출발 / 취소 결과 재확인")
				: bPendingCancel ? NSLOCTEXT("RPGOnlineLobby", "RetryOriginalCancellation", "원래 취소 요청 재확인")
				: NSLOCTEXT("RPGOnlineLobby", "RetryOriginalDeparture", "원래 출발 요청 재확인"));
	}
	Enable(TEXT("RequestDungeonDepartureButton"), View.bCanRefresh && Flow && !bDepartureUncertain && Flow->CanSetDeparture(false),
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, Member, Waiting, Protocol, Leader,
		{Session.DepartureRequestedAt.IsEmpty(), Block::DepartureQueued}});
	Enable(TEXT("CancelDungeonDepartureButton"), View.bCanRefresh && Flow && !bDepartureUncertain && Flow->CanSetDeparture(true),
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, Member, Waiting, Protocol, Leader,
		{!Session.DepartureRequestedAt.IsEmpty(), Block::DepartureNotQueued}});
	Enable(TEXT("RetryDungeonDepartureButton"), View.bCanRefresh && Flow && bDepartureUncertain
		&& (Flow->CanSetDeparture(false) || Flow->CanSetDeparture(true)),
		{Authenticated, Owned, NoAbandonment, {bDepartureUncertain, Block::NoPendingDeparture}, Member, Waiting, Protocol, Leader});
	const bool bAbandonmentTesting = Flow && Flow->IsAbandonmentTestingEnabled();
	if (auto* Button = Buttons.FindRef(TEXT("AbandonDungeonSessionButton")).Get())
	{
		RPGOnlineLobbyLayout::SetControlVisibility(*Button,
			bAbandonmentTesting ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		Enable(TEXT("AbandonDungeonSessionButton"), !View.bBusy && View.bCanLoadCharacters && HasOwnedSelection()
			&& Flow->CanAbandonDungeonSession() && !bParty, {Authenticated, Owned, NoParty, Member});
	}
	if (AbandonmentConfirmation) AbandonmentConfirmation->SetVisibility(bAbandonmentConfirmationOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Enable(TEXT("ConfirmDungeonAbandonmentButton"), bAbandonmentConfirmationOpen && CanConfirmAbandonment());
	Enable(TEXT("CancelDungeonAbandonmentButton"), bAbandonmentConfirmationOpen);
	Enable(TEXT("CreateSteamPartyButton"), bReady && View.bCanLeave && !bParty, {Authenticated, Owned, NoAbandonment, Member, NoParty, Waiting});
	Enable(TEXT("FindSteamPartiesButton"), View.bCanCreateSession && !bParty,
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, NoParty, NoActive});
	Enable(TEXT("JoinSteamPartyButton"), View.bCanCreateSession && !bParty
		&& FoundParties.IsValidIndex(PartyIndex) && FoundParties[PartyIndex].bJoinable,
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, NoParty, NoActive,
		{FoundParties.IsValidIndex(PartyIndex), Block::PartySelectionRequired},
		{FoundParties.IsValidIndex(PartyIndex) && FoundParties[PartyIndex].bJoinable, Block::PartyNotJoinable}});
	Enable(TEXT("AcceptSteamInviteButton"), View.bCanCreateSession && !bParty && Steam && Steam->HasPendingPartyInvite(),
		{Authenticated, Owned, NoAbandonment, DepartureStorage, NoPendingDeparture, NoParty, NoActive,
		{Steam && Steam->HasPendingPartyInvite(), Block::InviteRequired}});
	Enable(TEXT("InviteSteamFriendsButton"), bReady && bParty, {Authenticated, Owned, Party});
	if (SteamFriendsBox && SteamFriendsStatus)
	{
		const bool bFriendsAvailable = Steam && Steam->CanReadSteamFriends();
		if (!bFriendsAvailable && (bLoadingSteamFriends || !SteamFriends.IsEmpty() || !SteamFriendsFeedback.IsEmpty()))
		{
			ResetSteamFriends();
		}
		const int32 FriendIndex = SteamFriendsBox->GetSelectedIndex();
		const bool bOnlineFriendSelected = SteamFriends.IsValidIndex(FriendIndex) && SteamFriends[FriendIndex].bOnline;
		FText FriendsStatus = SteamFriendsFeedback;
		if (!bFriendsAvailable)
		{
			FriendsStatus = NSLOCTEXT("RPGOnlineLobby", "SteamFriendsUnavailable", "Steam으로 로그인하면 친구 목록을 볼 수 있습니다.");
		}
		else if (FriendsStatus.IsEmpty() && SteamFriends.IsEmpty())
		{
			FriendsStatus = NSLOCTEXT("RPGOnlineLobby", "SteamFriendsPrompt", "Steam 친구 목록을 불러오세요.");
		}
		SteamFriendsStatus->SetText(FriendsStatus);
		SteamFriendsStatus->SetVisibility(FriendsStatus.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		RPGOnlineLobbyLayout::SetControlVisibility(*SteamFriendsBox, SteamFriends.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		SteamFriendsBox->SetIsEnabled(bReady && !bLoadingSteamFriends);
		Enable(TEXT("LoadSteamFriendsButton"), bReady && bFriendsAvailable && !bLoadingSteamFriends,
			{Authenticated, Owned, {bFriendsAvailable, Block::SteamDisabled}});
		Enable(TEXT("InviteSelectedSteamFriendButton"), bReady && bFriendsAvailable && bParty && bOnlineFriendSelected,
			{Authenticated, Owned, Party});
		if (auto* Button = Buttons.FindRef(TEXT("InviteSelectedSteamFriendButton")).Get())
		{
			RPGOnlineLobbyLayout::SetControlVisibility(*Button,
				SteamFriends.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		}
	}
	Enable(TEXT("PublishSteamServerButton"), bReady && bParty && View.bCanEnter,
		{Authenticated, Owned, Party, NoAbandonment, DepartureStorage, NoPendingDeparture, Member,
		{Flow && Flow->GetDungeonAdmissionBlockReason().IsEmpty(), Block::AdmissionBlocked}, {View.bCanEnter, Block::ServerNotReady}});
	Enable(TEXT("LeaveSteamPartyButton"), bReady && bParty && (!Flow->HasActiveDungeonSession() || View.bCanLeave),
		{Authenticated, Owned, Party, NoAbandonment, {NoActive.bSatisfied || Waiting.bSatisfied, Block::WaitingRequired}});
	Enable(TEXT("JoinDevelopmentSessionButton"), IsDevelopmentUIEnabled() && View.bCanCreateSession && !bParty,
		{{IsDevelopmentUIEnabled(), Block::DevelopmentOnly}, Authenticated, Owned, NoAbandonment,
		DepartureStorage, NoPendingDeparture, NoParty, NoActive});
	if (CharactersBox) CharactersBox->SetIsEnabled(View.bCanSelectCharacter && !bParty && !bUnsavedConfiguration && !OwnedCharacters.IsEmpty());
	if (CharacterName) CharacterName->SetIsEnabled(View.bCanCreateCharacter);
	if (CreationClassBox) CreationClassBox->SetIsEnabled(View.bCanCreateCharacter && bCreationOptionsReady && !bLoadingCreationOptions && !CreationClasses.IsEmpty());
	if (DevelopmentSteamId)
	{
		const FString PinnedId = Web ? Web->GetAuthenticatedSteamId() : FString();
		if (!PinnedId.IsEmpty()) DevelopmentSteamId->SetText(FText::FromString(PinnedId));
		DevelopmentSteamId->SetIsEnabled(View.bCanLogin && PinnedId.IsEmpty());
	}
	if (DevelopmentSessionId) DevelopmentSessionId->SetIsEnabled(IsDevelopmentUIEnabled() && View.bCanCreateSession && !bParty);
	if (PartiesBox)
	{
		PartiesBox->SetIsEnabled(View.bCanCreateSession && !bParty);
		RPGOnlineLobbyLayout::SetControlVisibility(*PartiesBox, FoundParties.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	// Avoid stacks of identical prerequisites. Never hide an available action,
	// including a restored request whose session has not been fetched yet.
	const auto ShowWhenRelevant = [this](FName Name, bool bRelevant)
	{
		if (auto* Button = Buttons.FindRef(Name).Get())
			RPGOnlineLobbyLayout::SetControlVisibility(*Button,
				bRelevant || Button->GetIsEnabled() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	};
	const bool bHasSession = !Session.DungeonSessionId.IsEmpty();
	ShowWhenRelevant(TEXT("RefreshDungeonSessionButton"), bHasSession || bDepartureUncertain);
	ShowWhenRelevant(TEXT("EnterDungeonButton"), bHasSession);
	ShowWhenRelevant(TEXT("LeaveDungeonSessionButton"), bHasSession && Waiting.bSatisfied);
	ShowWhenRelevant(TEXT("RequestDungeonDepartureButton"), bHasSession && Waiting.bSatisfied && Session.DepartureRequestedAt.IsEmpty());
	ShowWhenRelevant(TEXT("CancelDungeonDepartureButton"), bHasSession && Waiting.bSatisfied && !Session.DepartureRequestedAt.IsEmpty());
	ShowWhenRelevant(TEXT("RetryDungeonDepartureButton"), bDepartureUncertain);
	ShowWhenRelevant(TEXT("JoinSteamPartyButton"), !FoundParties.IsEmpty());
	ShowWhenRelevant(TEXT("AcceptSteamInviteButton"), Steam && Steam->HasPendingPartyInvite());
	ShowWhenRelevant(TEXT("InviteSteamFriendsButton"), bParty);
	ShowWhenRelevant(TEXT("PublishSteamServerButton"), bParty);
	ShowWhenRelevant(TEXT("LeaveSteamPartyButton"), bParty);
	RefreshCharacterPresentation();
	FText Status = NSLOCTEXT("RPGOnlineLobby", "LoginNeeded", "로그인 후 캐릭터를 선택하세요.");
	const FString Error = !UIError.IsEmpty() ? UIError : Flow && !Flow->GetLastErrorCode().IsEmpty()
		? Flow->GetLastErrorCode() : Flow && !Flow->GetDungeonAdmissionBlockReason().IsEmpty()
		? Flow->GetDungeonAdmissionBlockReason() : Steam ? Steam->GetLastErrorCode() : FString();
	if (!Web || !Auth || !Flow) Status = NSLOCTEXT("RPGOnlineLobby", "Unavailable", "온라인 서비스가 준비되지 않았습니다.");
	else if (Lobby && Lobby->IsFrontendTravelPending())
		Status = NSLOCTEXT("RPGOnlineLobby", "FrontendTravelPending", "화면을 불러오고 있습니다.");
	else if (Lobby && Lobby->HasFrontendTravelFailed())
		Status = NSLOCTEXT("RPGOnlineLobby", "FrontendTravelFailed", "화면을 열 수 없습니다. 다시 시도하세요.");
	else if (bAbandonmentConfirmationOpen)
		Status = NSLOCTEXT("RPGOnlineLobby", "ConfirmingAbandonment", "아직 포기 요청을 보내지 않았습니다. 아래 내용을 확인한 뒤 포기하거나 취소하세요.");
	else if (bLoggingIn || Auth->IsLoginRequestInFlight())
		Status = NSLOCTEXT("RPGOnlineLobby", "LoginBusy", "계정을 확인하고 있습니다. 잠시 기다려 주세요.");
	else if (bCreatingCharacter) Status = NSLOCTEXT("RPGOnlineLobby", "CreatingAdventurer", "캐릭터를 만들고 있습니다.");
	else if (TownAdmissionRequest) Status = NSLOCTEXT("RPGOnlineLobby", "TownPending", "마을 채널을 준비하고 있습니다.");
	else if (View.bBusy) Status = NSLOCTEXT("RPGOnlineLobby", "Busy", "요청 처리 / 이동 중...");
	else if (!Web->HasAccessToken() && !Web->GetAuthenticatedSteamId().IsEmpty())
		Status = NSLOCTEXT("RPGOnlineLobby", "AuthenticationExpired", "인증이 만료되었습니다. 같은 Steam 계정으로 다시 로그인하세요. 캐릭터와 던전 선택은 유지됩니다.");
	else if (ConfigurationPanel && ConfigurationPanel->HasUnresolvedSave())
		Status = NSLOCTEXT("RPGOnlineLobby", "ConfigurationUnconfirmed", "스킬 구성의 저장 결과를 먼저 확인하세요. 같은 저장 요청을 재확인할 수 있습니다.");
	else if (EquipmentPanel && EquipmentPanel->HasUnresolvedCommand())
		Status = NSLOCTEXT("RPGOnlineLobby", "EquipmentUnconfirmed", "장비 성장 · 제작에서 이전 작업의 결과를 먼저 확인하세요. 원래 요청으로 재확인할 수 있습니다.");
	else if (Flow->HasQueuedDungeonAbandonment())
		Status = NSLOCTEXT("RPGOnlineLobby", "AbandonmentQueued", "던전 포기를 확인했습니다. 아직 포기 요청을 보내지 못했습니다. 같은 계정으로 로그인하고 포기 확인 버튼으로 요청하세요. 서버 영수증 전에는 보상 제외가 확정되지 않습니다.");
	else if (Flow->HasUnresolvedDungeonAbandonment())
		Status = NSLOCTEXT("RPGOnlineLobby", "AbandonmentUnconfirmed", "포기 결과를 아직 확인하지 못했습니다. 세션과 캐릭터를 유지하며 같은 포기 요청으로 결과를 재확인하세요. 새 던전 입장은 확인이 끝난 뒤 가능합니다.");
	else if (Flow->HasDepartureRecoveryError())
		Status = NSLOCTEXT("RPGOnlineLobby", "DepartureRecoveryStorageError", "저장된 출발 요청을 복원하거나 정리하지 못했습니다. 저장 공간 / 권한을 확인한 뒤 복원·새로고침 또는 결과 재확인을 다시 시도하세요. 새 출발은 차단됩니다.");
	else if (bDepartureUncertain)
	{
		const FText Intent = bPendingCancel ? NSLOCTEXT("RPGOnlineLobby", "CancellationIntent", "취소")
			: NSLOCTEXT("RPGOnlineLobby", "DepartureIntent", "출발");
		if (Session.DungeonSessionId.IsEmpty())
			Status = FText::Format(NSLOCTEXT("RPGOnlineLobby", "RestoredDepartureNeedsSessionByIntent", "저장된 {0} 요청을 복원했습니다. 진행 중인 세션 복원 버튼으로 서버 상태를 먼저 확인하세요. 새 요청은 만들지 않습니다."), Intent);
		else if (Flow->CanSetDeparture(bPendingCancel))
			Status = FText::Format(NSLOCTEXT("RPGOnlineLobby", "DepartureRetryReadyByIntent", "{0} 요청의 결과가 아직 미확정입니다. 원래 요청 재확인 버튼을 누르면 같은 ID와 버전으로 다시 확인합니다. 새 출발이나 반대 의도 요청은 보내지 않습니다."), Intent);
		else
			Status = FText::Format(NSLOCTEXT("RPGOnlineLobby", "DepartureNeedsRefreshByIntent", "저장된 {0} 요청을 유지하고 있습니다. 세션을 새로고침해 서버 상태를 확인하세요. 재확인이 가능해질 때까지 새 요청은 차단됩니다."), Intent);
	}
	else if (Same(Error, TEXT("dungeon_abandoned")))
		Status = NSLOCTEXT("RPGOnlineLobby", "Abandoned", "서버가 이 캐릭터의 던전 포기를 확인했습니다. 이번 던전 보상에서 제외됐으며 새 던전에 참가할 수 있습니다.");
	else if (Same(Error, TEXT("dungeon_reconnect_grace_expired")))
		Status = NSLOCTEXT("RPGOnlineLobby", "ReconnectGraceExpired", "10분 재접속 유예가 만료되어 이번 던전에 다시 입장할 수 없습니다. 세션 정보를 새로고침하세요. 이미 확정된 보상은 회수되지 않습니다.");
	else if (Same(Error, TEXT("dungeon_member_not_active")))
		Status = NSLOCTEXT("RPGOnlineLobby", "MemberNotActive", "현재 이 캐릭터로 입장할 수 있는 던전이 아닙니다. 세션 정보를 새로고침하세요.");
	else if (Same(Error, TEXT("dungeon_connection_lost")) || Same(Error, TEXT("dungeon_connection_failed"))
		|| Same(Error, TEXT("dungeon_connection_closed")))
		Status = NSLOCTEXT("RPGOnlineLobby", "ConnectionRecovered", "던전 연결을 종료하고 로비로 돌아왔습니다. 세션 정보를 유지했습니다. 보상은 서버 정산을 확인해야 합니다. 같은 계정으로 새로고침하거나 재접속하세요. 던전 포기 처리는 아직 하지 않았습니다.");
	else if (Same(Error, TEXT("backend_logged_out")))
		Status = NSLOCTEXT("RPGOnlineLobby", "LoggedOut", "백엔드에서 로그아웃했습니다. 로그인 후 캐릭터를 다시 선택하세요. Steam 자체의 로그인 계정은 변경하지 않습니다.");
	else if (Same(Error, TEXT("backend_logout_failed")))
		Status = NSLOCTEXT("RPGOnlineLobby", "LogoutFailed", "로그아웃 결과를 확인하지 못했습니다. 계정 정보를 유지했습니다. 다시 시도하세요.");
	else if (Same(Error, TEXT("backend_login_failed")))
		Status = IsDevelopmentUIEnabled()
			? NSLOCTEXT("RPGOnlineLobby", "DevelopmentLoginFailed", "로그인하지 못했습니다. 개발 서버의 실행 상태와 개발 로그인이 허용되어 있는지 확인한 뒤 다시 시도하세요.")
			: NSLOCTEXT("RPGOnlineLobby", "SteamLoginFailed", "로그인하지 못했습니다. Steam 실행 상태와 서버 연결을 확인한 뒤 다시 시도하세요.");
	else if (Same(Error, TEXT("invalid_development_steam_id")))
		Status = NSLOCTEXT("RPGOnlineLobby", "InvalidDevelopmentId", "개발 계정 ID는 17자리 숫자로 입력하세요.");
	else if (Same(Error, TEXT("invalid_character_name")))
		Status = NSLOCTEXT("RPGOnlineLobby", "InvalidCharacterName", "이름은 앞뒤 공백을 제외하고 2~20자로 입력하세요. 줄바꿈과 제어 문자는 사용할 수 없습니다.");
	else if (Same(Error, TEXT("load_characters_failed")))
		Status = NSLOCTEXT("RPGOnlineLobby", "CharacterListFailed", "캐릭터 목록을 불러오지 못했습니다. 목록 새로고침으로 다시 확인하세요.");
	else if (Same(Error, TEXT("create_character_failed")))
		Status = NSLOCTEXT("RPGOnlineLobby", "CharacterCreationFailed", "캐릭터 생성 결과를 확인하지 못했습니다. 목록을 새로고침해 생성 여부와 이름을 확인하세요.");
	else if (Same(Error, TEXT("riding_command_unresolved")))
		Status = NSLOCTEXT("RPGOnlineLobby", "RidingCommandUnconfirmed", "탈것 작업 결과를 확인한 뒤 다시 시도하세요.");
	else if (Same(Error, TEXT("shop_command_unresolved")))
		Status = NSLOCTEXT("RPGOnlineLobby", "ShopCommandUnconfirmed", "상점에서 거래 결과와 가방 갱신을 확인한 뒤 다시 시도하세요.");
	else if (!Error.IsEmpty()) Status = FText::Format(NSLOCTEXT("RPGOnlineLobby", "Error", "요청 실패: {0} — 새로고침 또는 재시도하세요."), FText::FromString(Error));
	else if (Web->HasAccessToken())
	{
		if (!bPreparationOpen) Status = FText::GetEmpty();
		else if (View.bCanEnter) Status = NSLOCTEXT("RPGOnlineLobby", "ServerReady", "서버가 준비됐습니다. 던전에 입장할 수 있습니다.");
		else if (Same(Session.State, TEXT("Waiting")))
			Status = Session.LeaderCharacterId.IsEmpty()
				? NSLOCTEXT("RPGOnlineLobby", "LegacyWaiting", "이전 버전의 대기 세션입니다. 나간 뒤 다시 생성하세요.")
				: Session.DepartureRequestedAt.IsEmpty()
					? NSLOCTEXT("RPGOnlineLobby", "Recruiting", "파티 모집 중 — 방장이 출발을 요청할 수 있습니다.")
					: NSLOCTEXT("RPGOnlineLobby", "DepartureQueued", "출발 요청됨 — 서버 배정 전에는 방장이 취소할 수 있습니다.");
		else if (Same(Session.State, TEXT("SettlementPending"))) Status = NSLOCTEXT("RPGOnlineLobby", "RewardPending", "던전 보상을 정산하고 있습니다.");
		else if (Flow->HasActiveDungeonSession()) Status = NSLOCTEXT("RPGOnlineLobby", "Waiting", "파티 / 서버 준비 대기 중 — 필요하면 새로고침하세요.");
		else Status = FText::GetEmpty(); // NextStepText already describes how to start.
	}
	if (StatusText) StatusText->SetText(Status);
	RefreshDungeonPartyPresentation();
	if (SessionText)
	{
		// Party size and difficulty are already in the roster and selection.
		// Keep the identifier available for explicit development joins only.
		const bool bShowSessionId = bHasSession && IsDevelopmentUIEnabled() && FParse::Param(FCommandLine::Get(), TEXT("RPGAdvancedLobby"));
		FText Summary;
		if (Same(Session.State, TEXT("Cleared"))) Summary = NSLOCTEXT("RPGOnlineLobby", "PreviousClear", "이전 던전을 완료했습니다.");
		else if (Same(Session.State, TEXT("Failed"))) Summary = NSLOCTEXT("RPGOnlineLobby", "PreviousFailure", "이전 던전 공략에 실패했습니다.");
		else if (Same(Session.State, TEXT("Closed"))) Summary = NSLOCTEXT("RPGOnlineLobby", "PreviousClosed", "이전 던전이 종료됐습니다.");
		if (bShowSessionId)
		{
			const FText Id = FText::Format(NSLOCTEXT("RPGOnlineLobby", "DevelopmentSessionId", "개발용 세션 ID  {0}"), FText::AsCultureInvariant(Session.DungeonSessionId));
			Summary = Summary.IsEmpty() ? Id : FText::Join(FText::FromString(TEXT("  ·  ")), Summary, Id);
		}
		SessionText->SetText(Summary);
		SessionText->SetVisibility(Summary.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	RefreshMenuPresentation();
	// A newly shown section must expose the current reasons on the very first frame.
	RefreshActionUnavailablePresentation();
	if (StatusText) StatusText->SetVisibility(StatusText->GetText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (NextStepText && NextStepText->GetText().IsEmpty()) NextStepText->SetVisibility(ESlateVisibility::Collapsed);
	if (bAbandonmentConfirmationOpen)
		RPGMenuFocus::Update(*this, {Buttons.FindRef(TEXT("CancelDungeonAbandonmentButton"))});
	else
		RPGMenuFocus::Update(*this, {Buttons.FindRef(TEXT("StartTutorialButton")), DevelopmentSteamId, Buttons.FindRef(TEXT("LoginDevelopmentButton")),
			Buttons.FindRef(TEXT("LoginSteamButton")), Buttons.FindRef(TEXT("ContinueWithCharacterButton")),
			CreationClassBox, CharacterName, LineupSlotButtons.IsEmpty() ? nullptr : LineupSlotButtons[0].Get(),
			Buttons.FindRef(TEXT("OpenCharacterCreationButton")), Buttons.FindRef(TEXT("OpenDungeonMenuButton")),
			Buttons.FindRef(TEXT("OpenSkillMenuButton")), DungeonsBox, DifficultyBox,
			Buttons.FindRef(TEXT("EnterDungeonButton")), Buttons.FindRef(TEXT("CreateDungeonSessionButton")),
			Buttons.FindRef(TEXT("RequestDungeonDepartureButton")), Buttons.FindRef(TEXT("CancelDungeonDepartureButton")),
			Buttons.FindRef(TEXT("RetryDungeonDepartureButton")),
			Buttons.FindRef(TEXT("ResumeDungeonSessionButton")), Buttons.FindRef(TEXT("RefreshDungeonSessionButton")),
			Buttons.FindRef(TEXT("ReloadCharactersButton")), Buttons.FindRef(TEXT("CloseLobbyDetailsButton")),
			Buttons.FindRef(TEXT("ChangeCharacterButton"))});
	RefreshInputNavigation();
}

void URPGOnlineLobbyWidget::RefreshEntryPresentation()
{
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	const bool bGameplayLobby = Lobby && Lobby->IsSeparateGameplayLobbyController(GetOwningPlayer());
	const bool bAuthenticated = Web && Web->HasAccessToken();
	const ESlateVisibility LoginVisibility = bAuthenticated ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	const bool bShowPreparation = bAuthenticated && bPreparationOpen
		&& (HasOwnedSelection() || bLoadingCharacters || bInitialCharacterLoadPending);
	const ESlateVisibility CharacterVisibility = bAuthenticated && !bShowPreparation && !bGameplayLobby
		? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	const bool bPageChanged = (LoginContent && LoginContent->GetVisibility() != LoginVisibility)
		|| (CharacterContent && CharacterContent->GetVisibility() != CharacterVisibility);
	auto* PC = GetOwningPlayer();
	const bool bRestoreFocus = bPageChanged && PC && (HasUserFocus(PC) || HasUserFocusedDescendants(PC));
	if (LoginContent) LoginContent->SetVisibility(LoginVisibility);
	if (auto* Width = LoginContent ? Cast<USizeBox>(LoginContent->GetParent()) : nullptr)
		Width->SetVisibility(LoginVisibility);
	if (CharacterContent) CharacterContent->SetVisibility(CharacterVisibility);
	if (LobbyContent) LobbyContent->SetVisibility(bShowPreparation ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (NextStepText) NextStepText->SetVisibility(bShowPreparation ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	// Expired credentials must still allow the existing confirmed logout path;
	// hiding the preparation page must not trap the pinned account at login.
	if (AccountSection) AccountSection->SetVisibility(Web && Web->HasPlayerLogoutCredential()
		? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (auto* SteamButton = Buttons.FindRef(TEXT("LoginSteamButton")).Get())
		RPGOnlineLobbyLayout::SetControlVisibility(*SteamButton,
			IsDevelopmentUIEnabled() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	if (TitleText) TitleText->SetText(!bAuthenticated ? NSLOCTEXT("RPGOnlineLobby", "GameTitle", "PROJECT RPG")
		: bShowPreparation || bGameplayLobby ? NSLOCTEXT("RPGOnlineLobby", "PreparationTitle", "로비")
		: bCharacterCreationOpen ? NSLOCTEXT("RPGOnlineLobby", "CreateCharacterTitle", "캐릭터 생성")
		: NSLOCTEXT("RPGOnlineLobby", "CharacterSelectionTitle", "캐릭터 선택"));
	if (LoginHintText)
	{
		LoginHintText->SetText(Web && !Web->GetAuthenticatedSteamId().IsEmpty()
			? NSLOCTEXT("RPGOnlineLobby", "ReentryHint", "접속을 갱신하려면 같은 계정으로 다시 로그인하세요. 선택한 캐릭터와 진행 중인 던전 정보는 유지됩니다.")
			: IsDevelopmentUIEnabled()
				? NSLOCTEXT("RPGOnlineLobby", "DevelopmentEntryHint", "테스트용 SteamID를 입력하세요. 실제 Steam 인증은 진행하지 않습니다.")
				: FParse::Param(FCommandLine::Get(), TEXT("nosteam"))
					? NSLOCTEXT("RPGOnlineLobby", "SteamDisabledEntryHint", "이 실행에서는 Steam 접속이 꺼져 있습니다. Steam을 활성화해 게임을 다시 실행하세요.")
					: FText::GetEmpty());
		LoginHintText->SetVisibility(LoginHintText->GetText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	// Return focus to this screen only if it already owned focus. The normal
	// candidate update then selects a control on the newly visible page.
	if (bRestoreFocus) SetUserFocus(PC);
}

bool URPGOnlineLobbyWidget::CanUse(FName Name)
{
	RefreshPresentation();
	const UButton* Button = Buttons.FindRef(Name);
	return Button && Button->GetIsEnabled() && !IsServiceAdmissionBlocked(Name);
}

bool URPGOnlineLobbyWidget::CanConfirmAbandonment() const
{
	return Flow && Web && Auth && HasOwnedSelection() && Flow->CanAbandonDungeonSession()
		&& !bLoadingCharacters && !bCreatingCharacter && !bLoggingIn && !Auth->IsLoginRequestInFlight()
		&& (!Steam || (!Steam->IsLobbyRequestInFlight() && !Steam->IsInPartyLobby()))
		&& Same(ConfirmAbandonmentSessionId, Flow->GetCurrentDungeonSession().DungeonSessionId)
		&& Same(ConfirmAbandonmentCharacterId, Flow->GetSelectedCharacterId())
		&& ConfirmAbandonmentSteamId == Web->GetAuthenticatedSteamId();
}

void URPGOnlineLobbyWidget::CloseAbandonmentConfirmation()
{
	bAbandonmentConfirmationOpen = false;
	ConfirmAbandonmentSessionId.Reset(); ConfirmAbandonmentCharacterId.Reset(); ConfirmAbandonmentSteamId.Reset();
	if (AbandonmentConfirmation) AbandonmentConfirmation->SetVisibility(ESlateVisibility::Collapsed);
}

void URPGOnlineLobbyWidget::OpenAbandonmentConfirmation()
{
	if (!CanUse(TEXT("AbandonDungeonSessionButton"))) return;
	UIError.Reset();
	ConfirmAbandonmentSessionId = Flow->GetCurrentDungeonSession().DungeonSessionId;
	ConfirmAbandonmentCharacterId = Flow->GetSelectedCharacterId();
	ConfirmAbandonmentSteamId = Web->GetAuthenticatedSteamId();
	bAbandonmentConfirmationOpen = true;
	RefreshPresentation();
	RPGConfirmationInput::Focus(*this, Buttons.FindRef(TEXT("CancelDungeonAbandonmentButton")));
}

void URPGOnlineLobbyWidget::CancelAbandonment()
{
	const bool bWasOpen = bAbandonmentConfirmationOpen;
	CloseAbandonmentConfirmation(); // No HTTP and no clearing of a previous uncertain mutation.
	RefreshPresentation();
	if (bWasOpen) RPGConfirmationInput::Focus(*this, Buttons.FindRef(TEXT("AbandonDungeonSessionButton")));
}

FReply URPGOnlineLobbyWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bAbandonmentConfirmationOpen && RPGConfirmationInput::IsBack(InKeyEvent))
	{
		if (!InKeyEvent.IsRepeat()) CancelAbandonment();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply URPGOnlineLobbyWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// Bubble only: editable text and open combo lists get the first opportunity
	// to cancel their own interaction. Authored Blueprint handlers keep priority.
	const FReply Reply = Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (!Reply.IsEventHandled() && RPGConfirmationInput::IsBack(InKeyEvent)
		&& bCharacterCreationOpen && CharacterContent && CharacterContent->IsVisible())
	{
		if (!InKeyEvent.IsRepeat()) CloseCharacterCreation();
		return FReply::Handled();
	}
	if (Reply.IsEventHandled() || !RPGConfirmationInput::IsBack(InKeyEvent)
		|| bAbandonmentConfirmationOpen || !bPreparationOpen || !CharacterContent
		|| !LobbyContent || !LobbyContent->IsVisible()) return Reply;
	// Reuse the button's fresh checks: dirty/uncertain saves, membership, party,
	// authentication and outstanding requests must not be bypassed by a key.
	if (bEquipmentMenuOpen || bSkillMenuOpen || bDungeonMenuOpen)
	{
		if (!InKeyEvent.IsRepeat()) CloseLobbyDetails();
		return FReply::Handled();
	}
	if (!InKeyEvent.IsRepeat()) ChangeCharacter();
	return FReply::Handled();
}

void URPGOnlineLobbyWidget::ConfirmAbandonment()
{
	if (!bAbandonmentConfirmationOpen || !CanConfirmAbandonment())
	{
		CloseAbandonmentConfirmation(); RefreshPresentation(); return;
	}
	const FString SessionId = ConfirmAbandonmentSessionId;
	const FString CharacterId = ConfirmAbandonmentCharacterId;
	const FString SteamId = ConfirmAbandonmentSteamId;
	CloseAbandonmentConfirmation(); // Re-entrant delegates cannot submit the same click twice.
	Flow->AbandonDungeonSession(GetOwningPlayer(), SessionId, CharacterId, SteamId);
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::PollSession()
{
	PollServiceStatus();
	AdvanceTutorialEntry();
	if (bInitialCharacterLoadPending) BeginCharacterLoad();
	RefreshPresentation();
	if (bPreparationOpen && ConfigurationPanel && !bTutorialEntryActive
		&& RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), IsDevelopmentUIEnabled()).bTraining)
		ConfigurationPanel->EnsureInitialLoad();
	if (Flow && Active(Flow->GetCurrentDungeonSession().State) && CurrentPresentation().bCanRefresh
		&& (bTutorialEntryActive || FPlatformTime::Seconds() < PollUntil)) Flow->RefreshDungeonSession();
}

void URPGOnlineLobbyWidget::BeginCharacterLoad()
{
	if (!Web || !CurrentPresentation().bCanLoadCharacters) return;
	// Consume once before dispatch, including synchronous/re-entrant failure.
	// Empty rosters and failed reads keep the existing explicit Reload action.
	bInitialCharacterLoadPending = false;
	UIError.Reset(); bLoadingCharacters = true;
	RefreshPresentation();
	Web->LoadCharacters();
}

void URPGOnlineLobbyWidget::LoginSteam()
{
	if (!CanUse(TEXT("LoginSteamButton"))) return;
	UIError.Reset(); bLoggingIn = true;
	if (Web->GetAuthenticatedSteamId().IsEmpty())
	{ OwnedCharacters.Reset(); bHasLoadedCharacterList = false; bPreparationOpen = false; }
	RefreshPresentation(); Auth->LoginToBackendWithSteam();
}

void URPGOnlineLobbyWidget::LoginDevelopment()
{
	if (!CanUse(TEXT("LoginDevelopmentButton")) || !DevelopmentSteamId) return;
	const FString Id = DevelopmentSteamId->GetText().ToString().TrimStartAndEnd();
	if (!FRPGBackendPlayerAuthState::IsSteamId(Id)) { UIError = TEXT("invalid_development_steam_id"); RefreshPresentation(); return; }
	UIError.Reset(); bLoggingIn = true;
	if (Web->GetAuthenticatedSteamId().IsEmpty())
	{ OwnedCharacters.Reset(); bHasLoadedCharacterList = false; bPreparationOpen = false; }
	RefreshPresentation(); Auth->LoginToDevelopmentBackend(Id);
}

void URPGOnlineLobbyWidget::LogoutBackend()
{
	if (!CanUse(TEXT("LogoutBackendButton"))) return;
	auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	if (!Lobby) return;
	UIError.Reset();
	// The coordinator checks frontend busy state before accepting the request.
	// Mark the UI pending only after acceptance, including synchronous failure.
	const bool bStarted = Lobby->LogoutFromBackend(GetOwningPlayer());
	bLoggingOut = bStarted && Web && Web->IsPlayerLogoutInFlight();
	if (!bStarted)
	{
		UIError = TEXT("backend_logout_failed");
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleLogout(const bool bSuccess)
{
	bLoggingOut = false;
	if (!bSuccess) { UIError = TEXT("backend_logout_failed"); RefreshPresentation(); return; }
	ResetSteamFriends();
	OwnedCharacters.Reset(); FoundParties.Reset(); PolledSessionId.Reset();
	bPreparationOpen = bHasLoadedCharacterList = false;
	bCharacterCreationOpen = false;
	CharacterPage = 0;
	PendingCreatedCharacterId.Reset();
	bCreationOptionsReady = bLoadingCreationOptions = false;
	CreationClasses.Reset();
	if (CreationClassBox) CreationClassBox->ClearOptions();
	bInitialCharacterLoadPending = false;
	bUpdatingOptions = true;
	if (CharactersBox) CharactersBox->ClearOptions();
	if (PartiesBox) PartiesBox->ClearOptions();
	bUpdatingOptions = false;
	if (CharacterName) CharacterName->SetText(FText::GetEmpty());
	if (DevelopmentSteamId) DevelopmentSteamId->SetText(FText::GetEmpty());
	if (DevelopmentSessionId) DevelopmentSessionId->SetText(FText::GetEmpty());
	UIError = TEXT("backend_logged_out");
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::ReloadCharacters() { if (CanUse(TEXT("ReloadCharactersButton"))) BeginCharacterLoad(); }

void URPGOnlineLobbyWidget::CreateCharacter()
{
	if (!CanUse(TEXT("CreateCharacterButton")) || !CharacterName) return;
	FString Name;
	if (!TryNormalizeCharacterName(CharacterName->GetText().ToString(), Name))
	{ UIError = TEXT("invalid_character_name"); RefreshPresentation(); return; }
	const auto* SelectedClass = GetSelectedCreationClass();
	if (!SelectedClass) return;
	const FString ClassId = SelectedClass->ClassId;
	UIError.Reset(); bCreatingCharacter = true;
	RefreshPresentation(); Web->CreateCharacter(Name, ClassId);
}

void URPGOnlineLobbyWidget::SelectCharacter(FString Option, ESelectInfo::Type)
{
	if (bUpdatingOptions) return;
	const auto* Character = OwnedCharacters.FindByPredicate([&](const FRPGBackendCharacter& Candidate)
		{ return Same(CharacterOption(Candidate), Option); });
	int32 Matches = 0;
	for (const auto& Candidate : OwnedCharacters) Matches += Same(CharacterOption(Candidate), Option) ? 1 : 0;
	if (!Character || Matches != 1) { UIError = TEXT("character_not_in_owned_roster"); RefreshPresentation(); return; }
	SelectOwnedCharacter(Character->CharacterId);
}

void URPGOnlineLobbyWidget::SelectOwnedCharacter(const FString& CharacterId)
{
	if (!CurrentPresentation().bCanSelectCharacter || (Steam && Steam->IsInPartyLobby())
		|| (ConfigurationPanel && ConfigurationPanel->HasUnsavedChanges()))
	{ RefreshPresentation(); return; }
	if (CharacterId.IsEmpty() || !OwnedCharacters.ContainsByPredicate([&](const FRPGBackendCharacter& Candidate)
		{ return Same(Candidate.CharacterId, CharacterId); })) return;
	if (Same(Flow->GetSelectedCharacterId(), CharacterId)) return;
	UIError.Reset();
	if (Flow->SelectCharacter(CharacterId))
	{
		bPreparationOpen = false;
		Flow->ResumeDungeonSession();
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::CreateSession()
{
	CreateSelectedDungeonSession();
}

void URPGOnlineLobbyWidget::ResumeSession()
{
	if (!CanUse(TEXT("ResumeDungeonSessionButton"))) return;
	UIError.Reset(); Flow->ResumeDungeonSession(); RefreshPresentation();
}

void URPGOnlineLobbyWidget::RefreshSession()
{
	if (!CanUse(TEXT("RefreshDungeonSessionButton"))) return;
	UIError.Reset(); PollUntil = FPlatformTime::Seconds() + 120.0;
	Flow->RefreshDungeonSession(); RefreshPresentation();
}

void URPGOnlineLobbyWidget::RequestDeparture()
{
	if (!CanUse(TEXT("RequestDungeonDepartureButton"))) return;
	UIError.Reset(); Flow->SetDeparture(false); RefreshPresentation();
}

void URPGOnlineLobbyWidget::CancelDeparture()
{
	if (!CanUse(TEXT("CancelDungeonDepartureButton"))) return;
	UIError.Reset(); Flow->SetDeparture(true); RefreshPresentation();
}

void URPGOnlineLobbyWidget::RetryDeparture()
{
	if (!CanUse(TEXT("RetryDungeonDepartureButton"))) return;
	UIError.Reset(); Flow->RetryDeparture(); RefreshPresentation();
}

void URPGOnlineLobbyWidget::LeaveSession()
{
	if (!CanUse(TEXT("LeaveDungeonSessionButton"))) return;
	UIError.Reset(); Flow->LeaveDungeonSession(); RefreshPresentation();
}

void URPGOnlineLobbyWidget::EnterDungeon()
{
	if (!CanUse(TEXT("EnterDungeonButton"))) return;
	UIError.Reset();
	if (Steam && Steam->IsInPartyLobby()) Steam->ConnectToDungeonServer(GetOwningPlayer());
	else Flow->ConnectToDungeon(GetOwningPlayer(), Flow->GetCurrentDungeonSession().ServerAddress);
	RefreshPresentation();
}

#define STEAM_ACTION(Method, ButtonName, Expression) \
void URPGOnlineLobbyWidget::Method() { if (!CanUse(TEXT(ButtonName)) || !Steam) return; UIError.Reset(); Expression; RefreshPresentation(); }
STEAM_ACTION(CreateSteamParty, "CreateSteamPartyButton", Steam->CreatePartyLobby(4))
STEAM_ACTION(FindSteamParties, "FindSteamPartiesButton", Steam->FindPartyLobbies())
STEAM_ACTION(AcceptSteamInvite, "AcceptSteamInviteButton", Steam->AcceptPendingPartyInvite())
STEAM_ACTION(InviteSteamFriends, "InviteSteamFriendsButton", Steam->ShowPartyInviteOverlay())
STEAM_ACTION(LeaveSteamParty, "LeaveSteamPartyButton", Steam->LeavePartyLobby())
STEAM_ACTION(PublishSteamServer, "PublishSteamServerButton", Steam->PublishDungeonServerAddress())
#undef STEAM_ACTION

void URPGOnlineLobbyWidget::ResetSteamFriends()
{
	++SteamFriendsRequest;
	bLoadingSteamFriends = false;
	SteamFriends.Reset();
	SteamFriendsFeedback = FText::GetEmpty();
	if (SteamFriendsBox) SteamFriendsBox->ClearOptions();
}

void URPGOnlineLobbyWidget::LoadSteamFriends()
{
	if (!CanUse(TEXT("LoadSteamFriendsButton")) || !SteamFriendsBox || !Steam)
	{
		return;
	}

	ResetSteamFriends();
	bLoadingSteamFriends = true;
	SteamFriendsFeedback = NSLOCTEXT("RPGOnlineLobby", "SteamFriendsLoading", "Steam 친구 목록을 불러오는 중입니다.");
	const uint32 Request = SteamFriendsRequest;
	auto Complete = [this, Request](bool bSuccess, TArray<FRPGSteamFriend> Friends)
	{
		if (Request != SteamFriendsRequest || !bLoadingSteamFriends)
		{
			return;
		}
		bLoadingSteamFriends = false;
		SteamFriends = MoveTemp(Friends);
		SteamFriendsFeedback = !bSuccess
			? NSLOCTEXT("RPGOnlineLobby", "SteamFriendsFailed", "Steam 친구 목록을 불러오지 못했습니다. 다시 시도하세요.")
			: SteamFriends.IsEmpty()
				? NSLOCTEXT("RPGOnlineLobby", "SteamFriendsEmpty", "Steam 친구가 없습니다.")
				: NSLOCTEXT("RPGOnlineLobby", "SteamFriendsSelect", "목록에서 친구를 선택하세요.");

		TMap<FString, int32> NameCounts;
		for (const FRPGSteamFriend& Friend : SteamFriends)
		{
			++NameCounts.FindOrAdd(Friend.DisplayName);
		}
		for (const FRPGSteamFriend& Friend : SteamFriends)
		{
			const FText Name = NameCounts.FindChecked(Friend.DisplayName) > 1
				? FText::Format(NSLOCTEXT("RPGOnlineLobby", "SteamFriendDuplicateName", "{0} (…{1})"),
					FText::FromString(Friend.DisplayName), FText::FromString(Friend.Id->ToString().Right(8)))
				: FText::FromString(Friend.DisplayName);
			const FText Presence = Friend.bOnline
				? NSLOCTEXT("RPGOnlineLobby", "SteamFriendOnline", "{0} · 온라인")
				: NSLOCTEXT("RPGOnlineLobby", "SteamFriendOffline", "{0} · 오프라인");
			SteamFriendsBox->AddOption(FText::Format(Presence, Name).ToString());
		}
		RefreshPresentation();
	};
	if (!Steam->ReadSteamFriends(FRPGSteamFriendsReadComplete::CreateWeakLambda(this, Complete)))
	{
		Complete(false, {});
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleSteamFriendSelected(FString, ESelectInfo::Type SelectionType)
{
	if (SelectionType != ESelectInfo::Direct && SteamFriendsBox)
	{
		const int32 Index = SteamFriendsBox->GetSelectedIndex();
		if (SteamFriends.IsValidIndex(Index))
		{
			SteamFriendsFeedback = SteamFriends[Index].bOnline
				? FText::GetEmpty()
				: NSLOCTEXT("RPGOnlineLobby", "SteamFriendOfflineHint", "오프라인 상태인 친구는 초대할 수 없습니다.");
			RefreshPresentation();
		}
	}
}

void URPGOnlineLobbyWidget::InviteSelectedSteamFriend()
{
	if (!CanUse(TEXT("InviteSelectedSteamFriendButton")) || !SteamFriendsBox || !Steam)
	{
		return;
	}
	const int32 Index = SteamFriendsBox->GetSelectedIndex();
	if (SteamFriends.IsValidIndex(Index))
	{
		SteamFriendsFeedback = Steam->InviteSteamFriend(*SteamFriends[Index].Id)
			? NSLOCTEXT("RPGOnlineLobby", "SteamFriendInviteSent", "Steam에 파티 초대를 보냈습니다.")
			: NSLOCTEXT("RPGOnlineLobby", "SteamFriendInviteFailed", "초대를 보내지 못했습니다. 친구의 접속 상태와 현재 파티를 확인하세요.");
		RefreshPresentation();
	}
}

void URPGOnlineLobbyWidget::JoinSteamParty()
{
	if (!CanUse(TEXT("JoinSteamPartyButton")) || !Steam || !PartiesBox) return;
	const int32 Index = PartiesBox->GetSelectedIndex();
	if (!FoundParties.IsValidIndex(Index)) return;
	UIError.Reset(); Steam->JoinPartyLobbyByIndex(FoundParties[Index].ResultIndex); RefreshPresentation();
}

void URPGOnlineLobbyWidget::JoinDevelopmentSession()
{
	if (!CanUse(TEXT("JoinDevelopmentSessionButton")) || !DevelopmentSessionId) return;
	const FString Id = DevelopmentSessionId->GetText().ToString().TrimStartAndEnd();
	FGuid Parsed;
	if (!FGuid::Parse(Id, Parsed)) { UIError = TEXT("invalid_dungeon_session_id"); RefreshPresentation(); return; }
	UIError.Reset(); Flow->JoinDungeonSession(Id); RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleLogin(bool bSuccess)
{
	if (!bLoggingIn) return;
	bLoggingIn = false;
	if (!bSuccess) UIError = TEXT("backend_login_failed");
	else
	{
		BeginCharacterLoad();
		bLoadingCreationOptions = false;
		BeginCreationOptionsLoad();
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleCharacters(const TArray<FRPGBackendCharacter>& Characters, bool bSuccess)
{
	if (!bLoadingCharacters) return;
	bLoadingCharacters = false;
	if (!bSuccess) { UIError = TEXT("load_characters_failed"); RefreshPresentation(); return; }
	const bool bFirstRoster = !bHasLoadedCharacterList;
	OwnedCharacters = Characters;
	bHasLoadedCharacterList = true;
	const FString SelectedId = Flow ? Flow->GetSelectedCharacterId() : FString();
	const int32 SelectedIndex = SelectedId.IsEmpty() ? INDEX_NONE : OwnedCharacters.IndexOfByPredicate(
		[&SelectedId](const FRPGBackendCharacter& Candidate) { return Same(Candidate.CharacterId, SelectedId); });
	if (bFirstRoster && SelectedIndex != INDEX_NONE)
		CharacterPage = SelectedIndex / ARPGCharacterLineupStage::SlotCount;
	if (SelectedIndex == INDEX_NONE)
	{
		bPreparationOpen = false;
		if (auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
			Lobby && !Lobby->HasFrontendTravelFailed()) Lobby->OpenCharacterSelection(GetOwningPlayer());
	}
	if (CharactersBox)
	{
		bUpdatingOptions = true;
		CharactersBox->ClearOptions();
		for (const auto& Character : OwnedCharacters) CharactersBox->AddOption(CharacterOption(Character));
		if (SelectedIndex != INDEX_NONE) CharactersBox->SetSelectedOption(GetCharacterOption(SelectedId));
		bUpdatingOptions = false;
	}
	if (!PendingCreatedCharacterId.IsEmpty())
	{
		const int32 Index = OwnedCharacters.IndexOfByPredicate([this](const FRPGBackendCharacter& Candidate)
			{ return Same(Candidate.CharacterId, PendingCreatedCharacterId); });
		if (Index != INDEX_NONE)
		{
			PendingCreatedCharacterId.Reset();
			CharacterPage = Index / ARPGCharacterLineupStage::SlotCount;
			const FString CreatedId = OwnedCharacters[Index].CharacterId;
			SelectOwnedCharacter(CreatedId);
		}
		else UIError = TEXT("load_characters_failed");
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleCharacterCreated(const FRPGBackendCharacter& Character, bool bSuccess)
{
	if (!bCreatingCharacter) return;
	bCreatingCharacter = false;
	if (!bSuccess) UIError = TEXT("create_character_failed");
	else
	{
		PendingCreatedCharacterId = Character.CharacterId;
		bCharacterCreationOpen = false;
		if (CharacterName) CharacterName->SetText(FText::GetEmpty());
		BeginCharacterLoad();
	}
	RefreshPresentation();
}

void URPGOnlineLobbyWidget::HandleFlow(ERPGDungeonClientFlowState, const FString&) { RefreshPresentation(); AdvanceTutorialEntry(); }
void URPGOnlineLobbyWidget::HandleSession(const FRPGDungeonSession& Session)
{
	if (!Same(PolledSessionId, Session.DungeonSessionId))
	{
		PolledSessionId = Session.DungeonSessionId;
		PollUntil = FPlatformTime::Seconds() + 120.0;
	}
	RefreshPresentation();
}
void URPGOnlineLobbyWidget::HandleSteamState(ERPGSteamLobbyState, const FString&) { RefreshPresentation(); }
void URPGOnlineLobbyWidget::HandleSteamLobby(const FRPGSteamLobbyInfo&) { RefreshPresentation(); }
void URPGOnlineLobbyWidget::HandleSteamSearch(const TArray<FRPGSteamLobbyInfo>& Results, bool bSuccess)
{
	FoundParties = bSuccess ? Results : TArray<FRPGSteamLobbyInfo>();
	if (PartiesBox)
	{
		PartiesBox->ClearOptions();
		for (const auto& Party : FoundParties)
			PartiesBox->AddOption(FString::Printf(TEXT("%s [%s] %d/%d"), *Party.OwnerName, *Party.LobbyId, Party.CurrentPlayers, Party.MaxPlayers));
	}
	RefreshPresentation();
}

FString URPGOnlineLobbyWidget::GetCharacterOption(const FString& CharacterId) const
{
	const auto* Character = OwnedCharacters.FindByPredicate([&](const FRPGBackendCharacter& Candidate)
		{ return Same(Candidate.CharacterId, CharacterId); });
	if (!Character) return FString();
	int32 Matches = 0;
	for (const auto& Candidate : OwnedCharacters) Matches += Same(Candidate.Name, Character->Name) ? 1 : 0;
	return Matches == 1 ? CharacterOption(*Character) : FString();
}
FText URPGOnlineLobbyWidget::GetDisplayedStatus() const { return StatusText ? StatusText->GetText() : FText::GetEmpty(); }
