#include "UI/Narrative/RPGNarrativeDialogueWidget.h"
#include "Narrative/RPGQuestGuide.h"
#include "UI/Narrative/RPGNarrativeWindowLayout.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Narrative/RPGNarrativeCoordinator.h"
#include "Narrative/RPGDialogueManager.h"
#include "Narrative/RPGQuestManager.h"
#include "UI/Narrative/RPGNarrativeHistoryPanel.h"
#include "UI/Narrative/RPGNarrativeStorySkipPanel.h"
#include "UI/Narrative/RPGNarrativeQuestTrackerWidget.h"
#include "UI/Narrative/RPGNarrativeTranscriptPanel.h"
#include "Narrative/RPGNarrativePresentation.h"
#include "Actor/Narrative/RPGNarrativeNPC.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Manager/HttpWebManager.h"
#include "UI/RPGWindowInputState.h"
#include "Manager/UIManager.h"
#include "InputCoreTypes.h"

void URPGNarrativeActionWidget::Configure(const FText& Label, const FString& DialogueId,
    const FString& ChoiceId, FRPGNarrativeAction Action, const bool bEntryPreview)
{
    Caption = Label; NodeId = DialogueId; OptionId = ChoiceId; OnAction = MoveTemp(Action); bPreview = bEntryPreview;
    if (LabelWidget) FRPGNarrativeWindowLayout::SetActionLabel(*LabelWidget, Caption, bPreview);
}
TSharedRef<SWidget> URPGNarrativeActionWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("NarrativeActionButton"));
        LabelWidget = WidgetTree->ConstructWidget<UTextBlock>();
        FRPGNarrativeWindowLayout::SetActionLabel(*LabelWidget, Caption, bPreview);
        Button->SetBackgroundColor(FLinearColor(.20f,.13f,.075f));
        LabelWidget->SetColorAndOpacity(FLinearColor(1.f,.87f,.61f));
        auto Font = LabelWidget->GetFont();
        Font.Size = 16;
        LabelWidget->SetFont(Font);
        Button->SetContent(LabelWidget); Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Click);
        WidgetTree->RootWidget = Button;
    }
    return Super::RebuildWidget();
}
void URPGNarrativeActionWidget::Click() { if (GetIsEnabled()) OnAction.ExecuteIfBound(NodeId, OptionId); }

TSharedRef<SWidget> URPGNarrativeDialogueWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        const auto Frame = FRPGNarrativeWindowLayout::Build(*WidgetTree);
        WindowBounds = Frame.Bounds; WindowBorder = Frame.Border; ContentScroll = Frame.Scroll;
        auto* Page = Frame.Content;
        auto Text = [&](const TCHAR* Name, UVerticalBox* Parent = nullptr)
        {
            auto* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
            Label->SetAutoWrapText(true); (Parent ? Parent : Page)->AddChildToVerticalBox(Label)->SetPadding(FMargin(0, 5)); return Label;
        };
        Text(TEXT("NarrativeTitle"), Frame.Header)->SetText(NSLOCTEXT("RPGNarrative", "Title", "인물과 이야기"));
        Speaker = Text(TEXT("NarrativeSpeaker")); Body = Text(TEXT("NarrativeBody"));
        Progress = Text(TEXT("NarrativeProgress")); Status = Text(TEXT("NarrativeStatus"));
        auto* Height = WidgetTree->ConstructWidget<USizeBox>(); Height->SetHeightOverride(205.f); Page->AddChildToVerticalBox(Height);
        auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(); Height->SetContent(Scroll);
        Scroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        Actions = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("NarrativeActions")); Scroll->AddChild(Actions);
        auto* JournalHeight = WidgetTree->ConstructWidget<USizeBox>(); JournalHeight->SetHeightOverride(120.f);
        Page->AddChildToVerticalBox(JournalHeight);
        auto* JournalScroll = WidgetTree->ConstructWidget<UScrollBox>(); JournalHeight->SetContent(JournalScroll);
        JournalScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        Journal = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NarrativeQuestJournal"));
        Journal->SetAutoWrapText(true); JournalScroll->AddChild(Journal);
        QuestTracker = WidgetTree->ConstructWidget<URPGNarrativeQuestTrackerWidget>(URPGNarrativeQuestTrackerWidget::StaticClass(), TEXT("NarrativeQuestTracking"));
        JournalScroll->AddChild(QuestTracker);
        TranscriptPanel = WidgetTree->ConstructWidget<URPGNarrativeTranscriptPanel>(URPGNarrativeTranscriptPanel::StaticClass(), TEXT("NarrativeTranscript"));
        JournalScroll->AddChild(TranscriptPanel);
        AccountHistory = WidgetTree->ConstructWidget<URPGNarrativeHistoryPanel>(URPGNarrativeHistoryPanel::StaticClass(), TEXT("NarrativeAccountHistory"));
        JournalScroll->AddChild(AccountHistory);
        StorySkip = WidgetTree->ConstructWidget<URPGNarrativeStorySkipPanel>(URPGNarrativeStorySkipPanel::StaticClass(), TEXT("NarrativeStorySkip"));
        JournalScroll->AddChild(StorySkip);
        auto Button = [&](const TCHAR* Name, const FText& Label, UVerticalBox* Parent = nullptr)
        {
            auto* Control = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
            Control->SetBackgroundColor(FLinearColor(.12f,.09f,.07f));
            auto* Caption = WidgetTree->ConstructWidget<UTextBlock>(); Caption->SetText(Label); Control->SetContent(Caption);
            (Parent ? Parent : Frame.Footer)->AddChildToVerticalBox(Control)->SetPadding(FMargin(0, 4)); return Control;
        };
        RefreshButton = Button(TEXT("NarrativeRefresh"), NSLOCTEXT("RPGNarrative", "Refresh", "대화 다시 확인"), Page);
        RefreshButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RefreshStory);
        RetryButton = Button(TEXT("NarrativeRetry"), NSLOCTEXT("RPGNarrative", "Retry", "진행 결과 다시 확인"));
        RetryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RetryChoice);
        Button(TEXT("NarrativeClose"), NSLOCTEXT("RPGNarrative", "Close", "닫기"))->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseScreen);
    }
    if (TranscriptPanel && Coordinator && Character.IsValid()) TranscriptPanel->Configure(Coordinator->GetTranscript(), Character);
    if (QuestTracker && Coordinator && Character.IsValid()) QuestTracker->Configure(Coordinator->GetQuestTracking(), Character, true);
    if (AccountHistory && Coordinator && Character.IsValid()) AccountHistory->Configure(Coordinator->GetAccountHistoryClient(), Character);
    if (StorySkip && Coordinator && Character.IsValid())
    {
        StorySkip->SetVisibility(bNPCContext ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        StorySkip->Configure(bNPCContext ? nullptr : Coordinator->GetStorySkipClient(), Coordinator->GetAccountHistoryClient(), Character);
    }
    return Super::RebuildWidget();
}
bool URPGNarrativeDialogueWidget::MatchesSelection() const
{
    if (!IsValid(Coordinator) || !Character.IsValid() || Coordinator->GetSelectedCharacterId() != Character) return false;
    const auto* Dungeon = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
    FGuid Selected;
    if (!Dungeon || !FGuid::Parse(Dungeon->GetSelectedCharacterId(), Selected) || Selected != Character) return false;
    if (!bNPCContext) return true;
    const auto* Web = GetGameInstance() ? GetGameInstance()->GetSubsystem<UHttpWebManager>() : nullptr;
    return SourceNPC.IsValid() && GetOwningPlayer() && SourcePawn.IsValid() && GetOwningPlayer()->GetPawn() == SourcePawn.Get()
        && SourceNPC->CanInteractWith(GetOwningPlayer()) && Web && Web->HasAccessToken()
        && Web->GetAuthenticatedSteamId() == NPCAccount && Web->GetApiUrl() == NPCEndpoint;
}
bool URPGNarrativeDialogueWidget::OpenForCharacter(const FGuid CharacterId)
{
    ReleaseNPCInput();
    bNPCContext = false; SourceNPC.Reset(); SourcePawn.Reset();
    return OpenContext(CharacterId);
}
bool URPGNarrativeDialogueWidget::OpenForNPC(const FGuid CharacterId, ARPGNarrativeNPC* NPC)
{
    if (!IsValid(NPC) || !NPC->CanInteractWith(GetOwningPlayer())) return false;
    auto* Dungeon = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
    auto* Web = GetGameInstance() ? GetGameInstance()->GetSubsystem<UHttpWebManager>() : nullptr;
    FGuid Selected;
    if (!Dungeon || !Web || !Web->HasAccessToken() || Web->GetAuthenticatedSteamId().IsEmpty()
        || !FGuid::Parse(Dungeon->GetSelectedCharacterId(), Selected) || Selected != CharacterId) return false;
    auto* Player = GetOwningLocalPlayer();
    auto* Flow = Player ? Player->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
    if (!Flow || (Flow->HasPendingChoice() && !Flow->HasPendingDungeonObjective() && !NPC->HasEntry(Flow->GetPendingDialogueId()))) return false;
    ReleaseNPCInput();
    bNPCContext = true; SourceNPC = NPC; SourcePawn = GetOwningPlayer()->GetPawn();
    NPCAccount = Web->GetAuthenticatedSteamId(); NPCEndpoint = Web->GetApiUrl();
    return OpenContext(CharacterId);
}
bool URPGNarrativeDialogueWidget::OpenContext(const FGuid CharacterId)
{
    auto* Player = GetOwningLocalPlayer();
    auto* Flow = Player ? Player->GetSubsystem<URPGNarrativeCoordinator>() : nullptr;
    const auto* Dungeon = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
    FGuid Selected;
    if (!CharacterId.IsValid() || !Flow || !Dungeon
        || !FGuid::Parse(Dungeon->GetSelectedCharacterId(), Selected) || Selected != CharacterId) return false;
    if (Flow->GetSelectedCharacterId() != CharacterId && !Flow->SelectCharacter(CharacterId)) return false;
    Unbind(); Coordinator = Flow; Character = CharacterId; FailureText = FText::GetEmpty(); OwnedDialogue.Reset();
    if (bNPCContext && !Flow->HasPendingChoice()) Flow->CloseDialogue();
    Coordinator->OnChanged.AddUniqueDynamic(this, &ThisClass::HandleChanged);
    Coordinator->OnRequestFinished.AddUniqueDynamic(this, &ThisClass::HandleFinished);
    CapturedNode.Reset(); CapturedSpeaker.Reset(); CapturedText.Reset();
    PresentedNode.Reset(); PresentedSpeaker.Reset(); PresentedText.Reset();
    if (ContentScroll) ContentScroll->ScrollToStart();
    if (TranscriptPanel) TranscriptPanel->Configure(Coordinator->GetTranscript(), Character);
    if (QuestTracker) QuestTracker->Configure(Coordinator->GetQuestTracking(), Character, true);
    if (AccountHistory) AccountHistory->Configure(Coordinator->GetAccountHistoryClient(), Character);
    if (StorySkip)
    {
        StorySkip->SetVisibility(bNPCContext ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        StorySkip->Configure(bNPCContext ? nullptr : Coordinator->GetStorySkipClient(), Coordinator->GetAccountHistoryClient(), Character);
    }
    if (bNPCContext)
    {
        NPCInput = UUIManager::Get(this)->GetPanelState();
        SetIsFocusable(true);
        const auto Input = NPCInput;
        if (!Input || !Input->BeginWindow(*GetOwningPlayer(), *this, 100, false,
            FSimpleDelegate::CreateUObject(this, &ThisClass::CloseScreen)) || !EnsureNPCContext())
        { Unbind(); ReleaseNPCInput(); return false; }
    }
    if (!Flow->IsBusy() && !Flow->HasPendingChoice()) Flow->Refresh();
    Render(); return true;
}
bool URPGNarrativeDialogueWidget::EnsureNPCContext()
{
    if (bNPCContext && !MatchesSelection()) { CloseScreen(); return false; }
    return true;
}
void URPGNarrativeDialogueWidget::FocusNPCInput()
{
    const auto Input = NPCInput;
    if (Input && IsInViewport() && EnsureNPCContext()) Input->FocusWindow(*this);
}
void URPGNarrativeDialogueWidget::ReleaseNPCInput()
{
    auto Input = MoveTemp(NPCInput);
    if (Input) Input->EndWindow(*this);
}
FReply URPGNarrativeDialogueWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Escape)
    {
        if (!Event.IsRepeat())
        {
            if (!UUIManager::Get(this)->CloseTopPanel(this)) CloseScreen();
        }
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}
void URPGNarrativeDialogueWidget::NativeConstruct() { Super::NativeConstruct(); Render(); }
void URPGNarrativeDialogueWidget::NativeTick(const FGeometry& Geometry, const float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    FRPGNarrativeWindowLayout::ApplyViewport(WindowBounds, WindowBorder, Geometry.GetLocalSize());
    if (!EnsureNPCContext()) return;
    const bool bReadable = MatchesSelection() && Coordinator->HasCurrentSnapshot();
    const bool bBusy = MatchesSelection() && Coordinator->IsBusy();
    const bool bPending = MatchesSelection() && Coordinator->HasPendingChoice();
    if (bReadable != bLastReadable || bBusy != bLastBusy || bPending != bLastPending) Render();
    CaptureDisplayedDialogue(Geometry);
}
void URPGNarrativeDialogueWidget::CaptureDisplayedDialogue(const FGeometry& ViewportGeometry)
{
    FRPGDialogueNode Active;
    if (!IsInViewport() || !IsVisible() || !MatchesSelection() || !Coordinator->HasCurrentSnapshot()
        || !Coordinator->GetDialogueManager()->GetActiveDialogue(Active) || (bNPCContext && Active.Id != OwnedDialogue)
        || !Body || !Speaker || !Body->IsVisible() || !Speaker->IsVisible()
        || !Body->GetText().EqualTo(Active.Text) || !Speaker->GetText().EqualTo(Active.Speaker))
    { CapturedNode.Reset(); CapturedSpeaker.Reset(); CapturedText.Reset(); return; }
    // Scrolling away and back keeps the same line stamp, including after an explicit log clear.
    if (!ContentScroll || !ContentScroll->IsVisible() || !FRPGNarrativeWindowLayout::HasVisibleArea(Body->GetCachedGeometry().GetRenderBoundingRect(),
        ContentScroll->GetCachedGeometry().GetRenderBoundingRect(), ViewportGeometry.GetRenderBoundingRect())) return;
    const auto Name = Active.Speaker.ToString(), Line = Active.Text.ToString();
    if (CapturedNode.Equals(Active.Id, ESearchCase::CaseSensitive) && CapturedSpeaker.Equals(Name, ESearchCase::CaseSensitive)
        && CapturedText.Equals(Line, ESearchCase::CaseSensitive)) return;
    if (auto Model = Coordinator->GetTranscript()) Model->Capture(Character, Active.Id);
    CapturedNode = Active.Id; CapturedSpeaker = Name; CapturedText = Line;
}
void URPGNarrativeDialogueWidget::Unbind()
{
    if (Coordinator)
    {
        Coordinator->OnChanged.RemoveDynamic(this, &ThisClass::HandleChanged);
        Coordinator->OnRequestFinished.RemoveDynamic(this, &ThisClass::HandleFinished);
    }
}
void URPGNarrativeDialogueWidget::NativeDestruct()
{
    Unbind();
    FRPGDialogueNode Active;
    auto* Dialogue = IsValid(Coordinator) && Coordinator->GetSelectedCharacterId() == Character ? Coordinator->GetDialogueManager() : nullptr;
    if (Dialogue && Dialogue->GetActiveDialogue(Active) && Active.Id == OwnedDialogue)
        Coordinator->CloseDialogue();
    ReleaseNPCInput();
    Coordinator = nullptr; OwnedDialogue.Reset(); Super::NativeDestruct();
}
void URPGNarrativeDialogueWidget::CloseScreen()
{
    Unbind();
    FRPGDialogueNode Active;
    auto* Dialogue = IsValid(Coordinator) && Coordinator->GetSelectedCharacterId() == Character ? Coordinator->GetDialogueManager() : nullptr;
    if (Dialogue && Dialogue->GetActiveDialogue(Active) && Active.Id == OwnedDialogue) Coordinator->CloseDialogue();
    OwnedDialogue.Reset(); ReleaseNPCInput(); RemoveFromParent();
}
FText URPGNarrativeDialogueWidget::GetDisplayedStatus() const { return Status ? Status->GetText() : FText::GetEmpty(); }
void URPGNarrativeDialogueWidget::RefreshStory()
{
    if (!EnsureNPCContext()) return;
    if (MatchesSelection()) { FailureText = FText::GetEmpty(); Coordinator->Refresh(); Render(); }
}
void URPGNarrativeDialogueWidget::RetryChoice()
{
    if (!EnsureNPCContext() || (bNPCContext && Coordinator->HasPendingChoice() && !Coordinator->HasPendingDungeonObjective()
        && !SourceNPC->HasEntry(Coordinator->GetPendingDialogueId()))) return;
    if (MatchesSelection()) { FailureText = FText::GetEmpty(); Coordinator->RetryPendingChoice(); Render(); }
}
void URPGNarrativeDialogueWidget::HandleChanged() { Render(); }
void URPGNarrativeDialogueWidget::HandleFinished(bool bSuccess, const FString&, bool bOutcomeUnknown)
{
    FailureText = bSuccess ? FText::GetEmpty() : bOutcomeUnknown
        ? NSLOCTEXT("RPGNarrative", "Unknown", "진행 결과를 아직 확인하지 못했습니다. 다시 확인해 주세요.")
        : NSLOCTEXT("RPGNarrative", "Failed", "대화를 확인하지 못했습니다. 연결 상태를 확인하고 다시 시도해 주세요.");
    Render();
}
void URPGNarrativeDialogueWidget::Act(const FString& DialogueId, const FString& ChoiceId)
{
    if (!EnsureNPCContext()) return;
    if (!GetIsEnabled() || !MatchesSelection() || !Coordinator->HasCurrentSnapshot() || Coordinator->IsBusy() || Coordinator->HasPendingChoice()) return;
    if (ChoiceId.IsEmpty())
    {
        if (bNPCContext && !SourceNPC->HasEntry(DialogueId)) return;
        if (Coordinator->BeginDialogue(DialogueId)) OwnedDialogue = DialogueId;
    }
    else
    {
        FRPGDialogueNode Active;
        if (Coordinator->GetDialogueManager()->GetActiveDialogue(Active) && Active.Id == DialogueId
            && (!bNPCContext || Active.Id == OwnedDialogue))
        {
            if (Coordinator->Choose(ChoiceId))
            {
                FRPGDialogueNode Current;
                OwnedDialogue = Coordinator->GetDialogueManager()->GetActiveDialogue(Current) ? Current.Id : FString();
            }
        }
    }
    Render();
}
void URPGNarrativeDialogueWidget::AddAction(const FText& Label, const FString& DialogueId, const FString& ChoiceId, bool bEnabled, bool bEntryPreview)
{
    auto* Row = CreateWidget<URPGNarrativeActionWidget>(this, URPGNarrativeActionWidget::StaticClass());
    if (!Row) return;
    Row->Configure(Label, DialogueId, ChoiceId, FRPGNarrativeAction::CreateUObject(this, &ThisClass::Act), bEntryPreview);
    Row->SetIsEnabled(bEnabled); Actions->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 5));
}
void URPGNarrativeDialogueWidget::Render()
{
    if (!Actions || !Speaker || !Body || !Status || !Journal) return;
    bLastReadable = MatchesSelection() && Coordinator->HasCurrentSnapshot();
    bLastBusy = MatchesSelection() && Coordinator->IsBusy();
    bLastPending = MatchesSelection() && Coordinator->HasPendingChoice();
    Actions->ClearChildren(); Speaker->SetText(FText::GetEmpty()); Body->SetText(FText::GetEmpty()); Progress->SetText(FText::GetEmpty());
    Journal->SetText(FText::GetEmpty());
    RefreshButton->SetIsEnabled(MatchesSelection() && !bLastBusy && !bLastPending);
    RetryButton->SetVisibility(bLastPending ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    RetryButton->SetIsEnabled(!bLastBusy);
    bool bShowingActive = false;
    if (bLastReadable)
    {
        const auto Quests = Coordinator->GetQuestManager()->GetQuests(Character);
        const int32 Done = Quests.FilterByPredicate([](const auto& Q) { return Q.Status == ERPGQuestStatus::Completed; }).Num();
        Progress->SetText(FText::Format(NSLOCTEXT("RPGNarrative", "Progress", "완료한 의뢰 {0}개"), FText::AsNumber(Done)));
        TArray<FText> Lines;
        for (const auto& Quest : Quests)
        {
            Lines.Add(FRPGNarrativePresentation::QuestHeading(Quest));
            if (Quest.Status == ERPGQuestStatus::Completed) continue;
            if (Quest.Objectives.IsEmpty())
                Lines.Add(FText::Format(NSLOCTEXT("RPGNarrative", "LegacyGoals", "  완료한 목표 {0}개"), FText::AsNumber(Quest.CompletedObjectives.Num())));
            for (int32 Index = 0; Index < Quest.Objectives.Num(); ++Index)
            {
                Lines.Add(FRPGNarrativePresentation::ObjectiveLine(Quest.Objectives[Index], Index));
            }
        }
        Journal->SetText(Lines.IsEmpty() ? NSLOCTEXT("RPGNarrative", "NoQuests", "수락한 의뢰가 없습니다.") : FText::Join(FText::FromString(TEXT("\n")), Lines));
        FRPGDialogueNode Active;
        if (Coordinator->GetDialogueManager()->GetActiveDialogue(Active) && (!bNPCContext || Active.Id == OwnedDialogue))
        {
            bShowingActive = true;
            Speaker->SetText(Active.Speaker); Body->SetText(Active.Text);
            const auto Name = Active.Speaker.ToString(), Line = Active.Text.ToString();
            if (ContentScroll && (!PresentedNode.Equals(Active.Id, ESearchCase::CaseSensitive)
                || !PresentedSpeaker.Equals(Name, ESearchCase::CaseSensitive) || !PresentedText.Equals(Line, ESearchCase::CaseSensitive)))
                ContentScroll->ScrollToStart();
            PresentedNode = Active.Id; PresentedSpeaker = Name; PresentedText = Line;
            for (const auto& Choice : Active.Choices) AddAction(Choice.Text, Active.Id, Choice.Id, !bLastBusy && !bLastPending);
        }
        else
        {
            const auto Nodes = Coordinator->GetDialogueManager()->GetAvailableDialogues();
            int32 Entries = 0;
            for (const auto& Node : Nodes)
                if (Node.bEntryPoint && (!bNPCContext || SourceNPC->HasEntry(Node.Id)))
                {
                    FText Preview = FText::Format(NSLOCTEXT("RPGNarrative", "Node", "{0}: {1}"), Node.Speaker, Node.Text);
                    if (const auto* Guide = RPGQuestGuide::Find(Node.QuestId))
                    {
                        const FString Action = Node.QuestAction == ERPGNarrativeQuestAction::Report ? TEXT("? 보고 가능") :
                            Node.QuestAction == ERPGNarrativeQuestAction::Accept ? TEXT("! 수락 가능") : TEXT("진행 중");
                        Preview = FText::FromString(FString::Printf(TEXT("[%s · %s]  %s  /  %s\n%s"),
                            *RPGQuestGuide::Kind(Guide->Category), *Action, *Guide->Name, *Node.Speaker.ToString(), *Node.Text.ToString()));
                    }
                    AddAction(Preview, Node.Id, FString(), !bLastBusy && !bLastPending, true);
                    ++Entries;
                }
            if (Entries == 0) Body->SetText(NSLOCTEXT("RPGNarrative", "Empty", "지금 진행할 수 있는 대화가 없습니다."));
        }
    }
    if (!bShowingActive)
    {
        if (!PresentedNode.IsEmpty() && ContentScroll) ContentScroll->ScrollToStart();
        PresentedNode.Reset(); PresentedSpeaker.Reset(); PresentedText.Reset();
    }
    Status->SetText(bLastBusy ? NSLOCTEXT("RPGNarrative", "Busy", "이야기를 확인하고 있습니다…") : !FailureText.IsEmpty() ? FailureText
        : bLastPending ? NSLOCTEXT("RPGNarrative", "Pending", "진행 결과를 다시 확인해 주세요.")
        : !bLastReadable ? NSLOCTEXT("RPGNarrative", "Load", "대화를 불러오려면 다시 확인해 주세요.") : FText::GetEmpty());
}
