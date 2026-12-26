#include "UI/Narrative/RPGQuestJournal.h"
#include "UI/Narrative/RPGQuestRoute.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Narrative/RPGQuestGuide.h"
#include "Narrative/RPGDialogueManager.h"
#include "Manager/UIManager.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "UI/HUD/RPGHUDLayout.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

namespace
{
    const FLinearColor Brass(.97f,.74f,.4f);
    const FLinearColor Parchment(.94f,.90f,.78f);
    const FLinearColor Jade(.4f,.91f,.8f);
    const FLinearColor Muted(.65f,.61f,.55f);

    TSharedRef<STextBlock> Line(const FString& Text, int32 Size, FLinearColor Color)
    {
        return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size))
            .ColorAndOpacity(Color).AutoWrapText(true).LineHeightPercentage(1.15f);
    }

    TSharedRef<SWidget> Button(const FString& Text, TFunction<void()> Action, bool bSelected = false)
    {
        return SNew(SButton).ContentPadding(FMargin(15,10)).ButtonColorAndOpacity(
            bSelected ? FLinearColor(.38f,.21f,.08f) : FLinearColor(.115f,.085f,.065f))
            .OnClicked_Lambda([Action=MoveTemp(Action)](){ Action(); return FReply::Handled(); })
            [Line(Text,16,bSelected ? Brass : Parchment)];
    }
}

bool URPGQuestJournal::Toggle(APlayerController* PC, bool bLobby)
{
    if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer() || !PC->GetGameInstance()) return false;
    auto* UI = UUIManager::Get(PC);
    if (auto* Current = Cast<URPGQuestJournal>(UI->GetTopUI())) return UI->CloseTopPanel(Current);
    if (!bLobby && (UI->HasUIOpen() || !PC->GetPawn() || PC->IsMoveInputIgnored())) return false;
    auto* Flow = PC->GetLocalPlayer()->GetSubsystem<URPGNarrativeCoordinator>();
    auto* Session = PC->GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>();
    FGuid Id;
    if (!Flow || !Session || !FGuid::Parse(Session->GetSelectedCharacterId(),Id) || !Id.IsValid()) return false;
    if (Flow->GetSelectedCharacterId() != Id && !Flow->SelectCharacter(Id)) return false;
    auto* Panel = CreateWidget<URPGQuestJournal>(PC);
    if (!Panel) return false;
    Panel->SetIsFocusable(true);
    Panel->Character = Id;
    Panel->Model = Flow->GetQuestTracking();
    Panel->Route = MakeShared<FRPGQuestRoute>();
    if (!Panel->Model) return false;
    Panel->Selection = Panel->Model->PinnedId();
    if (!Flow->IsBusy() && !Flow->HasPendingChoice()) Flow->Refresh();
    // The lobby is a viewport overlay. A player-screen panel would be hidden underneath it.
    return UI->OpenPanel(*Panel, 155, FSimpleDelegate::CreateUObject(Panel,&ThisClass::Close),
        bLobby ? ERPGPanelInput::PreserveInputMode : ERPGPanelInput::Modal, !bLobby);
}

void URPGQuestJournal::Close() { RemoveFromParent(); }

FReply URPGQuestJournal::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::M && !Event.IsControlDown() && !Event.IsAltDown())
    {
        if (!Event.IsRepeat() && !Selection.IsEmpty()) { bMap = !bMap; Refresh(); }
        return FReply::Handled();
    }
    if (Event.GetKey() == EKeys::Escape || (Event.GetKey() == EKeys::J && !Event.IsControlDown()
        && !Event.IsShiftDown() && !Event.IsAltDown()))
    {
        if (!Event.IsRepeat())
        {
            if (bMap && Event.GetKey() == EKeys::Escape) { bMap = false; Refresh(); }
            else UUIManager::Get(this)->CloseTopPanel(this);
        }
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

TSharedRef<SWidget> URPGQuestJournal::RebuildWidget()
{
    Rendered.Reset();
    auto Page = SNew(SVerticalBox);
    Page->AddSlot().AutoHeight().Padding(6,0,6,16)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().VAlign(VAlign_Center)[Line(TEXT("의뢰 수첩"),26,Brass)]
        + SHorizontalBox::Slot().AutoWidth()[
            SNew(SButton).ContentPadding(FMargin(15,10)).ButtonColorAndOpacity(FLinearColor(.115f,.085f,.065f))
            .OnClicked_Lambda([this]{ if (Model) Model->bCompact = !Model->bCompact; return FReply::Handled(); })
            [SNew(STextBlock).ColorAndOpacity(Parchment).Font(FCoreStyle::GetDefaultFontStyle("Bold",16))
                .Text_Lambda([this]{ return FText::FromString(Model && Model->bCompact ? TEXT("HUD 펼치기") : TEXT("HUD 접기")); })]
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(10,0)[Button(TEXT("닫기   Esc"),[this]{ UUIManager::Get(this)->CloseTopPanel(this); })]
    ];
    Page->AddSlot()
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(.38f).Padding(4,0,16,0)[SAssignNew(List,SScrollBox)]
        + SHorizontalBox::Slot().FillWidth(.62f).Padding(16,0,4,0)[SAssignNew(Detail,SScrollBox)]
    ];
    Retry = Button(TEXT("저장 결과 재확인"),[this]
    {
        FRPGNarrativeTrackingContext Current;
        auto* Local = GetOwningLocalPlayer();
        auto* Flow = Local ? Local->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
        if (Flow && Flow->GetSelectedCharacterId() == Character && Model && Model->Context(Current)
            && Current.Character == Character && Current.bReadable && Current.bNeedsConfirmation)
            Flow->RetryPendingChoice();
        Refresh();
    }, true);
    Page->AddSlot().AutoHeight().Padding(8,15,8,0)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().VAlign(VAlign_Center)
            [SAssignNew(Footer,STextBlock).AutoWrapText(true).ColorAndOpacity(Jade).Font(FCoreStyle::GetDefaultFontStyle("Bold",15))]
        + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Retry.ToSharedRef()]
    ];
    Refresh();
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0,0,0,.42f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(1060).HeightOverride(720)
            [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Brass).Padding(2)
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(32)
                    .BorderBackgroundColor(FLinearColor(.035f,.026f,.021f))[Page]]]];
}

void URPGQuestJournal::Refresh()
{
    using namespace RPGQuestGuide;
    if (!Model || !List || !Detail || !Footer) return;
    FRPGNarrativeTrackingContext View;
    const bool bCurrent = Model->Context(View) && View.Character == Character && View.bReadable;
    auto* PC = GetOwningPlayer();
    auto* Flow = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
    if (View.Character.IsValid() && View.Character != Character)
    {
        UUIManager::Get(this)->CloseTopPanel(this);
        return;
    }
    Retry->SetVisibility(bCurrent && View.bNeedsConfirmation ? EVisibility::Visible : EVisibility::Collapsed);
    if (!bCurrent)
    {
        if (!Rendered.IsEmpty()) { Rendered.Reset(); List->ClearChildren(); Detail->ClearChildren(); }
        bMap = false;
        Footer->SetText(FText::FromString(Flow && Flow->IsBusy() ? TEXT("의뢰 기록 확인 중…") : TEXT("기록을 읽을 수 없습니다. 연결 후 수첩을 다시 열어 주세요.")));
        return;
    }
    TArray<FString> Offers;
    if (Flow && Flow->GetDialogueManager())
        for (const auto& Node : Flow->GetDialogueManager()->GetAvailableDialogues())
            if (Node.QuestAction == ERPGNarrativeQuestAction::Accept && Find(Node.QuestId))
                Offers.AddUnique(Node.QuestId);
    Offers.Sort();
    const auto* Selected = View.Quests.FindByPredicate([&](const auto& Row){ return Row.QuestId == Selection; });
    if (!Selected && !Offers.Contains(Selection))
    {
        bMap = false;
        Selected = View.Quests.FindByPredicate([](const auto& Row){return Row.Status != ERPGQuestStatus::Completed;});
        if (!Selected && Offers.IsEmpty() && !View.Quests.IsEmpty()) Selected = &View.Quests[0];
        Selection = Selected ? Selected->QuestId : Offers.IsEmpty() ? FString() : Offers[0];
    }
    if (Selected && Selected->Status == ERPGQuestStatus::Completed) bMap = false;
    if (PC) Route->Update(*PC,Selected,View,true,Selection);
    const FString Alert = View.bNeedsConfirmation ? FString(TEXT("서버 응답을 확인하지 못했습니다. 마지막 요청의 결과를 확인하세요.")) : Model->Notice();
    FString Help = TEXT("개인 의뢰   /   새 의뢰는 로비의 인물과 이야기 또는 현장의 ! 표식에서 받으세요.");
    if (bMap) Help = TEXT("북쪽 기준   ·   파랑 나   /   ! 수락   /   > 목표   /   탐 탐색 범위   /   ? 보고      Esc 상세 보기");
    Footer->SetText(FText::FromString(Alert.IsEmpty() ? Help : Alert));
    FString Key = Selection + TEXT("|") + Model->PinnedId() + (bMap ? TEXT("|map") : TEXT("|info")) + Route->Offer;
    for (const auto& Row : View.Quests)
    {
        Key += Row.QuestId + Row.Title.ToString() + Summary(Row);
        for (const auto& Goal : Row.Objectives) Key += Label(Row,Goal) + (Goal.bCompleted ? TEXT("+") : TEXT("-"));
    }
    Key += FString::Join(Offers,TEXT("|"));
    if (bMap) Key += Route->Direction;
    if (Key == Rendered) return;
    Rendered = Key;
    List->ClearChildren(); Detail->ClearChildren(); Detail->ScrollToStart();
    for (const auto Status : {ERPGQuestStatus::Active,ERPGQuestStatus::ReadyToReport,ERPGQuestStatus::Completed})
    {
        const FString Group = Status == ERPGQuestStatus::Active ? TEXT("진행 중") :
            Status == ERPGQuestStatus::ReadyToReport ? TEXT("보고 가능") : TEXT("완료");
        int32 Count = 0;
        for (const auto& Row : View.Quests) if (Row.Status == Status) ++Count;
        List->AddSlot().Padding(3,12,0,7)[Line(FString::Printf(TEXT("%s   %d"),*Group,Count),17,Status==ERPGQuestStatus::ReadyToReport?Jade:Brass)];
        for (const auto& Row : View.Quests)
        {
            if (Row.Status != Status) continue;
            const FString Id = Row.QuestId;
            const FString Pin = Id == Model->PinnedId() ? TEXT("[추적] ") : TEXT("");
            List->AddSlot().Padding(0,3)[Button(Pin + Kind(Row.Category) + TEXT("  ·  ") + Row.Title.ToString(),
                [this,Id]{ Selection = Id; bMap = false; Refresh(); }, Id == Selection)];
        }
    }
    if (!Offers.IsEmpty())
    {
        List->AddSlot().Padding(3,12,0,7)[Line(TEXT("!  수락 가능"),17,Brass)];
        for (const FString& Id : Offers)
        {
            const auto* Entry = Find(Id);
            List->AddSlot().Padding(0,3)[Button(TEXT("!  ") + Kind(Entry->Category) + TEXT("  ·  ") + Entry->Name,
                [this,Id]{ Selection = Id; bMap = false; Refresh(); }, Id == Selection)];
        }
    }
    auto Add = [&](const FString& Text, int32 Size, FLinearColor Color)
    {
        Detail->AddSlot().Padding(0,5)[Line(Text,Size,Color)];
    };
    const auto* Guide = Find(Selection);
    if (!Selected && !Guide)
    {
        Add(TEXT("수락한 의뢰가 없습니다"),22,Brass);
        Add(Help,18,Parchment);
        return;
    }
    Add(Selected ? Selected->Title.ToString() : TEXT("!   ") + Guide->Name,23,Brass);
    if (bMap)
    {
        Detail->AddSlot().Padding(0,6)[Button(TEXT("상세 보기"),[this]{ bMap = false; Refresh(); })];
        if (Route->Primary())
            Add((Selected ? Summary(*Selected) : Guide->Contact) + TEXT("   /   ") + Route->Direction,14,Jade);
        else
        {
            Add(Route->Direction,18,Jade);
            if (Guide) Add(Guide->Region + TEXT("  ·  ") + Guide->Contact,16,Parchment);
            Add(TEXT("현지에 입장하면 현재 위치와 주변 의뢰가 표시됩니다."),15,Muted);
        }
        return;
    }
    if (Guide)
    {
        Add(Guide->Region + TEXT("    /    ") + Guide->Contact,16,Jade);
        Add(Guide->Description,16,Parchment);
    }
    if (!Selected)
    {
        Add(TEXT("수락 위치   ·   ") + Route->Direction,17,Brass);
        Add(TEXT("! 표식의 인물과 대화해서 의뢰를 받으세요."),15,Muted);
        Detail->AddSlot().Padding(0,14)[Button(TEXT("수락 위치 확인    M"),[this]{ bMap = true; Refresh(); })];
        return;
    }
    if (Selected->Status == ERPGQuestStatus::ReadyToReport) Add(Summary(*Selected),19,Jade);
    const auto* Goal = Next(*Selected);
    for (const auto& Objective : Selected->Objectives)
    {
        const bool bLocked = Locked(*Selected,Objective);
        const FString State = Objective.bCompleted ? TEXT("[완료]  ") : bLocked ? TEXT("[잠김]  ") :
            &Objective == Goal ? TEXT("▶  ") : TEXT("[가능]  ");
        Add(State + Label(*Selected,Objective), &Objective == Goal ? 18 : 15,
            Objective.bCompleted || bLocked ? Muted : &Objective == Goal ? Brass : Parchment);
        if (const auto* Data = Step(*Selected,Objective.Id); Objective.bCompleted && Data && !Data->Finding.IsEmpty())
            Add(Data->Finding,14,Parchment);
    }
    if (Guide) Add(TEXT("완료 보상   ·   ") + (Guide->Reward.IsEmpty() ?
        FString(TEXT("별도 지급 없음  /  전투 보상은 던전 정산 시 지급")) : Guide->Reward),15,Muted);
    if (Selected->Status != ERPGQuestStatus::Completed)
    {
        const bool bPinned = Model->PinnedId() == Selection;
        Detail->AddSlot().Padding(0,14,0,5)[Button(bPinned ? TEXT("추적 해제") : TEXT("이 의뢰 추적"),[this,bPinned]{
            if (bPinned) Model->Clear(Character); else Model->Track(Character,Selection);
            Refresh();
        },true)];
        Detail->AddSlot().Padding(0,4)[Button(TEXT("지도에서 위치 확인    M"),[this]{ bMap = true; Refresh(); })];
    }
}

void URPGQuestJournal::NativeTick(const FGeometry& Geometry, float Seconds)
{
    Super::NativeTick(Geometry,Seconds);
    Elapsed += Seconds;
    if (Elapsed >= .2f) { Elapsed = 0; Refresh(); }
}

int32 URPGQuestJournal::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
    const int32 Top = Super::NativePaint(Args,Geometry,Cull,Elements,Layer,Style,bEnabled);
    if (!bMap || !Route || !Route->Primary() || !GetOwningPlayerPawn()) return Top;
    Route->PaintMap(Geometry,Elements,Top+1,FVector2D(Geometry.GetLocalSize())*.5+FVector2D(185,100),
        174.,*GetOwningPlayerPawn(),true,false);
    return Top+4;
}

void URPGQuestJournal::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    List.Reset(); Detail.Reset(); Footer.Reset(); Retry.Reset();
}
