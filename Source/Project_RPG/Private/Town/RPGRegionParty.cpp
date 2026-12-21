#include "Town/RPGRegionParty.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Manager/HttpWebManager.h"
#include "Misc/CommandLine.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Online/RPGOnlineLobbySubsystem.h"
#include "Online/RPGServiceStatusSubsystem.h"
#include "RegionTravel/RPGRegionTravelComponent.h"
#include "Serialization/JsonSerializer.h"
#include "UI/Lobby/RPGOnlineLobbyDevelopmentProfile.h"
#include "UI/Lobby/RPGOnlineLobbyWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RPGRegionParty"

FHttpRequestPtr UHttpWebManager::CreateRegionPartyRequest(const FGuid& Character, FName Action,
	const FString& Id, TFunction<void(int32, FString)> Complete)
{
	FString Endpoint, Account;
	if (!Character.IsValid() || !GetPlayerEquipmentContext(Endpoint, Account)) return {};
	const FString Auth = PlayerAuth.Authorization(FPlatformTime::Seconds());
	if (Auth.IsEmpty()) return {};
	auto Request = FHttpModule::Get().CreateRequest();
	FString Url = Endpoint / TEXT("characters") / Character.ToString(EGuidFormats::DigitsWithHyphensLower) / TEXT("town/party");
	const bool bInbox = Action == TEXT("inbox");
	if (bInbox) Url /= TEXT("inbox");
	else if (!Action.IsNone())
	{
		FGuid Key;
		if ((Action != TEXT("invite") && Action != TEXT("accept")) || !FGuid::Parse(Id, Key) || !Key.IsValid()) return {};
		Url /= Action == TEXT("invite") ? TEXT("invite") : TEXT("accept");
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(FString::Printf(TEXT("{\"id\":\"%s\"}"), *Key.ToString(EGuidFormats::DigitsWithHyphensLower)));
	}
	Request->SetURL(Url);
	Request->SetVerb(Action.IsNone() || bInbox ? TEXT("GET") : TEXT("POST"));
	Request->SetHeader(TEXT("Authorization"), Auth);
	Request->SetTimeout(10.f);
	Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, Endpoint, Account, Complete = MoveTemp(Complete)](FHttpRequestPtr Req, FHttpResponsePtr Res, bool bOk)
		{
			FString Current, User;
			if (!GetPlayerEquipmentContext(Current, User) || Current != Endpoint || User != Account ||
				!AcceptPlayerResponse(Req, Res, bOk) || !bOk || !Res || Res->GetContent().Num() > 65536)
			{
				Complete(0, {});
				return;
			}
			Complete(Res->GetResponseCode(), Res->GetContentAsString());
		});
	return Request;
}

namespace RPGRegionParty
{
static FText Destination(const FString& Dungeon, const FString& Difficulty)
{
	const FText Name = Dungeon == TEXT("Progression.FirstBoss") ? LOCTEXT("First", "첫 보스") :
		Dungeon == TEXT("Progression.Intro3") ? LOCTEXT("Rescue", "입문 3 · 함께 열어야 하는 길") :
		Dungeon == TEXT("Dungeon.RaidSwordMan") ? LOCTEXT("Sword", "검사 레이드") : FText::FromString(Dungeon);
	const FText Mode = Difficulty == TEXT("Normal") ? LOCTEXT("Normal", "일반") :
		Difficulty == TEXT("Hard") ? LOCTEXT("HardMode", "고난도") : FText::FromString(Difficulty);
	return FText::Format(LOCTEXT("Destination", "{0} · {1}"), Name, Mode);
}

class SPartyMenu final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPartyMenu) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, APlayerController* PC, const FSlateFontInfo& InFont)
	{
		Controller = PC;
		Font = InFont;
		if (auto* GI = PC->GetGameInstance())
		{
			Lobby = GI->GetSubsystem<URPGOnlineLobbySubsystem>();
			Web = GI->GetSubsystem<UHttpWebManager>();
			Flow = GI->GetSubsystem<URPGDungeonSessionSubsystem>();
			Service = GI->GetSubsystem<URPGServiceStatusSubsystem>();
		}
		ChildSlot
		[
			SNew(SBox).WidthOverride(320.f).MaxDesiredHeight(410.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()[SAssignNew(Rows, SVerticalBox)]
			]
		];
	}

	// Tick only while the menu is visible. Leave membership and departure
	// reconciliation to the same session coordinator used in the lobby.
	void Tick(const FGeometry& Geometry, double Now, float Delta) override
	{
		SCompoundWidget::Tick(Geometry, Now, Delta);
		if (!Controller.IsValid() || !Lobby.IsValid() || !Web.IsValid() || !Flow.IsValid()) return;
		if (Now < NextCheck) return;
		NextCheck = Now + .2;
		const auto Session = Flow->GetCurrentDungeonSession();
		const bool bReady = Lobby->CanManageRegionParty(Controller.Get());
		const bool bRetry = Lobby->CanRecoverRegionDeparture(Controller.Get());
		const bool bBlocked = Service.IsValid() && Service->MatchesBackend(Web->GetApiUrl()) && Service->GetState().IsDraining();
		const bool bRecruiting = Session.State == TEXT("Waiting") && Session.DepartureRequestedAt.IsEmpty()
			&& Session.LeaderCharacterId == Flow->GetSelectedCharacterId();
		if (bRecruiting != bReadingPeers)
		{
			bReadingPeers = bRecruiting;
			NextRead = 0.;
			Peers.Empty();
			Invites.Empty();
		}
		if (bReady && !Request && Now >= NextRead)
		{
			NextRead = Now + 6.;
			if (Service.IsValid()) Service->Refresh(Web->GetApiUrl());
			if (!bBlocked && bRecruiting) Send(NAME_None, {});
			else if (!bBlocked && !Flow->HasActiveDungeonSession()) Send(TEXT("inbox"), {});
		}
		const FString Key = Session.DungeonSessionId + Session.State + Session.DepartureRequestId +
			LexToString(Session.LobbyRevision) + Flow->GetLastErrorCode() + LexToString(bReady) +
			LexToString(bRetry) + LexToString(bBlocked) + LexToString(Flow->IsRequestInFlight());
		if (Key == Previous && !bDirty) return;
		Previous = Key;
		bDirty = false;
		Rows->ClearChildren();
		Label(LOCTEXT("Title", "현장 파티"));
		if (!Notice.IsEmpty()) Label(Notice);
		if (bRetry)
		{
			if (Flow->HasUnresolvedDeparture())
			{
				Label(LOCTEXT("Unconfirmed", "출발 결과를 확인하지 못했습니다. 파티원이 바뀌었다면 먼저 명단을 확인하세요."));
				Button(LOCTEXT("Recheck", "서버에서 현재 파티 확인"), [this] { return Flow->RefreshDungeonSession(); });
				Button(LOCTEXT("Retry", "같은 출발 요청 다시 확인"), [this] { return Flow->RetryDeparture(); });
			}
			else Label(LOCTEXT("Recovery", "출발 기록을 확인할 수 없습니다. 재접속 후 다시 확인하세요."));
			return;
		}
		if (!bReady)
		{
			Label(LOCTEXT("Busy", "진행 중인 요청이나 이동이 끝날 때까지 기다려 주세요."));
			return;
		}
		if (bBlocked) Label(LOCTEXT("Drain", "점검 준비 중에는 새 파티와 입장이 제한됩니다."));
		if (!Flow->GetLastErrorCode().IsEmpty())
			Label(LOCTEXT("Failure", "요청을 완료하지 못했습니다. 파티와 입장 조건을 다시 확인하세요."));
		const FString Character = Flow->GetSelectedCharacterId();
		const auto View = URPGOnlineLobbyWidget::BuildPresentation(true, true, false, false, false, false,
			true, Character, Session, Flow->GetFlowState(), Flow->GetDungeonAdmissionBlockReason());
		if (View.bCanCreateSession)
		{
			const auto Profile = RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), URPGOnlineLobbyWidget::IsDevelopmentUIEnabled());
			if (!bBlocked && Profile.Error.IsEmpty() && !Profile.bTraining)
			{
				const FString Target = Profile.bIntro3Duo ? TEXT("Progression.Intro3") :
					Profile.bFirstBossOnly ? TEXT("Progression.FirstBoss") : TEXT("Dungeon.RaidSwordMan");
				Button(FText::Format(LOCTEXT("CreateNormal", "{0} 파티 만들기"), Destination(Target, TEXT("Normal"))),
					[this, Target] { return Flow->CreateDungeonSession(Target, TEXT("Normal")); });
				if (Profile.bAllowPartyHard)
					Button(LOCTEXT("Hard", "첫 보스 고난도 파티 만들기"), [this] { return Flow->CreateDungeonSession(TEXT("Progression.FirstBoss"), TEXT("Hard")); });
			}
			if (View.bCanResume) Button(LOCTEXT("Resume", "기존 파티 확인"), [this] { return Flow->ResumeDungeonSession(); });
			if (!bBlocked) ShowList(true);
		}
		else
		{
			Label(Destination(Session.DungeonId, Session.Difficulty));
			Label(FText::Format(LOCTEXT("Count", "파티원 {0}명"), Session.Members.Num()));
			for (const auto& Member : Session.Members)
			{
				const FText Name = Member.CharacterId == Character ? LOCTEXT("Me", "나") :
					(Member.CharacterName.IsEmpty() ? LOCTEXT("Member", "파티원") : FText::FromString(Member.CharacterName));
				Label(Member.CharacterId == Session.LeaderCharacterId ? FText::Format(LOCTEXT("Leader", "파티장  {0}"), Name) : Name);
			}
			if (View.bCanRefresh) Button(LOCTEXT("Refresh", "파티 상태 새로고침"), [this] { return Flow->RefreshDungeonSession(); });
			if (View.bCanLeave && Session.DepartureRequestedAt.IsEmpty())
				Button(LOCTEXT("Leave", "파티 탈퇴"), [this] { return Flow->LeaveDungeonSession(); });
			if (!bBlocked && Flow->CanSetDeparture(false))
			{
				const auto Profile = RPGOnlineLobbyDevelopmentProfile::Resolve(FCommandLine::Get(), URPGOnlineLobbyWidget::IsDevelopmentUIEnabled());
				if (Session.Members.Num() < Profile.MinimumPartySize)
					Label(FText::Format(LOCTEXT("Recruit", "출발하려면 {0}명 이상이 필요합니다. 동료가 합류하면 파티 상태를 새로고침하세요."), Profile.MinimumPartySize));
				else
					Button(LOCTEXT("Depart", "던전 출발 요청"), [this] { return Flow->SetDeparture(false); });
				ShowList(false);
			}
			if (Flow->CanSetDeparture(true))
				Button(LOCTEXT("Cancel", "출발 요청 취소"), [this] { return Flow->SetDeparture(true); });
			if (View.bCanEnter && !bBlocked && Lobby->CanEnterDungeonFromRegion(Controller.Get()))
				Button(LOCTEXT("Enter", "배정된 던전 입장"), [this] {
					auto* Region = Controller->FindComponentByClass<URPGRegionTravelComponent>();
					return Region && Region->RequestDungeonEntry();
				});
			else if (!Session.DepartureRequestedAt.IsEmpty())
				Label(LOCTEXT("Waiting", "서버 배정 후 파티 상태를 새로고침하고 입장하세요."));
		}
	}

private:
	void Label(const FText& Text)
	{
		Rows->AddSlot().AutoHeight().Padding(6.f, 3.f)
			[SNew(STextBlock).Text(Text).Font(Font).WrapTextAt(292.f)];
	}

	void Button(const FText& Text, TFunction<bool()> Click)
	{
		Rows->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(SButton)
			.OnClicked_Lambda([this, Click = MoveTemp(Click)] {
				if (Controller.IsValid() && Lobby.IsValid() && Web.IsValid() && Flow.IsValid() &&
					(Lobby->CanManageRegionParty(Controller.Get()) || Lobby->CanRecoverRegionDeparture(Controller.Get())))
				{
					Notice = Click() ? FText() : LOCTEXT("Blocked", "현재 요청할 수 없습니다. 잠시 뒤 다시 확인하세요.");
					bDirty = true;
				}
				return FReply::Handled();
			})
			[SNew(STextBlock).Text(Text).Font(Font).Margin(FMargin(6.f)).WrapTextAt(276.f)]
		];
	}

	void ShowList(bool bInvites)
	{
		const auto& List = bInvites ? Invites : Peers;
		if (List.IsEmpty())
			Label(bInvites ? LOCTEXT("Empty", "받은 현장 초대가 없습니다.") : LOCTEXT("Alone", "같은 채널에 초대할 동료가 없습니다."));
		for (const auto& Pair : List)
		{
			Button(FText::Format(bInvites ? LOCTEXT("Accept", "{0} · 초대 수락") : LOCTEXT("Invite", "{0} 초대"),
				Pair.Value), [this, bInvites, Key = Pair.Key] {
					return Send(bInvites ? TEXT("accept") : TEXT("invite"), Key);
				});
		}
	}

	bool Send(FName Action, const FString& Id)
	{
		FGuid Character;
		if (Request || !FGuid::Parse(Flow->GetSelectedCharacterId(), Character)) return false;
		Request = Web->CreateRegionPartyRequest(Character, Action, Id,
			[Weak = TWeakPtr<SPartyMenu>(SharedThis(this)), Character, Action](int32 Code, FString Body)
			{
				const auto Self = Weak.Pin();
				if (!Self) return;
				Self->Request.Reset();
				Self->Receive(Character, Action, Code, Body);
			});
		if (Request && Request->ProcessRequest()) return true;
		Request.Reset();
		return false;
	}

	void Receive(FGuid Character, FName Action, int32 Code, const FString& Body)
	{
		FGuid Current;
		if (!Controller.IsValid() || !Lobby.IsValid() || !Web.IsValid() || !Flow.IsValid() ||
			!FGuid::Parse(Flow->GetSelectedCharacterId(), Current) || Current != Character ||
			!Lobby->CanManageRegionParty(Controller.Get())) return;
		const bool bInbox = Action == TEXT("inbox");
		if ((bInbox && bReadingPeers) || (Action.IsNone() && !bReadingPeers)) return;
		TSharedPtr<FJsonObject> Json;
		if (Code < 200 || Code >= 300 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json) || !Json)
		{
			bDirty = true;
			Peers.Reset();
			Invites.Reset();
			Notice = LOCTEXT("Expired", "초대 또는 채널 상태가 바뀌었습니다. 목록을 다시 확인하세요.");
			return;
		}
		if (Action == TEXT("accept"))
		{
			bDirty = true;
			FString Session;
			FGuid Parsed;
			Invites.Reset();
			if (!Json->TryGetStringField(TEXT("sessionId"), Session) || !FGuid::Parse(Session, Parsed) ||
				!Parsed.IsValid() || !Flow->JoinDungeonSession(Session))
				Notice = LOCTEXT("JoinFailed", "파티에 참가할 수 없습니다.");
			return;
		}
		if (Action == TEXT("invite"))
		{
			bDirty = true;
			Notice = LOCTEXT("Sent", "초대를 보냈습니다. 동료가 지역 메뉴에서 수락할 수 있습니다.");
			return;
		}
		auto Read = [this, &Json](const TCHAR* Field, TMap<FString, FText>& List, bool bInvitation)
		{
			TMap<FString, FText> Updated;
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (!Json->TryGetArrayField(Field, Values))
			{
				bDirty |= !List.IsEmpty();
				List.Reset();
				return;
			}
			for (const auto& Value : *Values)
			{
				const TSharedPtr<FJsonObject>* Row = nullptr;
				FString Id, Name;
				FGuid Key;
				if (Value && Value->TryGetObject(Row) && Row && *Row &&
					(*Row)->TryGetStringField(TEXT("id"), Id) && FGuid::Parse(Id, Key) && Key.IsValid() &&
					(*Row)->TryGetStringField(TEXT("name"), Name) && !Name.IsEmpty() && Name.Len() <= 20)
				{
					FText LabelText = FText::FromString(Name);
					bool bWalking = false;
					if (!bInvitation && (*Row)->TryGetBoolField(TEXT("walking"), bWalking) && bWalking)
						LabelText = FText::Format(LOCTEXT("WalkingPeer", "광촌 수레 동행 · {0}"), LabelText);
					if (bInvitation)
					{
						FString Dungeon, Difficulty;
						if (!(*Row)->TryGetStringField(TEXT("dungeonId"), Dungeon) ||
							!(*Row)->TryGetStringField(TEXT("difficulty"), Difficulty)) continue;
						LabelText = FText::Format(LOCTEXT("Proposal", "{0}\n{1}"), LabelText, Destination(Dungeon, Difficulty));
					}
					Updated.Add(Id, MoveTemp(LabelText));
				}
			}
			if (Updated.Num() == List.Num())
			{
				bool bSame = true;
				for (const auto& Pair : Updated)
				{
					const FText* PreviousLabel = List.Find(Pair.Key);
					if (!PreviousLabel || !PreviousLabel->EqualTo(Pair.Value)) { bSame = false; break; }
				}
				if (bSame) return;
			}
			List = MoveTemp(Updated);
			bDirty = true;
		};
		if (!bInbox)
		{
			Read(TEXT("peers"), Peers, false);
			// A roster hint can only trigger a read. Never use it to approve departure.
			int64 Revision = 0;
			const auto Session = Flow->GetCurrentDungeonSession();
			if (Session.State == TEXT("Waiting") && Session.LeaderCharacterId == Flow->GetSelectedCharacterId()
				&& Json->TryGetNumberField(TEXT("lobbyRevision"), Revision) && Revision > Session.LobbyRevision)
				Flow->RefreshDungeonSession();
		}
		Read(TEXT("invites"), Invites, true);
	}

	TWeakObjectPtr<APlayerController> Controller;
	TWeakObjectPtr<URPGOnlineLobbySubsystem> Lobby;
	TWeakObjectPtr<URPGDungeonSessionSubsystem> Flow;
	TWeakObjectPtr<UHttpWebManager> Web;
	TWeakObjectPtr<URPGServiceStatusSubsystem> Service;
	FHttpRequestPtr Request;
	TMap<FString, FText> Peers, Invites;
	TSharedPtr<SVerticalBox> Rows;
	FSlateFontInfo Font;
	FText Notice;
	FString Previous;
	double NextCheck = 0;
	double NextRead = 0;
	bool bReadingPeers = false;
	bool bDirty = true;
};

TSharedRef<SWidget> MakeMenu(APlayerController* Owner, const FSlateFontInfo& Font)
{
	return SNew(SPartyMenu, Owner, Font);
}
}

#undef LOCTEXT_NAMESPACE
