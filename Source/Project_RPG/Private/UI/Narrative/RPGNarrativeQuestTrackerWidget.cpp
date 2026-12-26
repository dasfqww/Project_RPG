#include "UI/Narrative/RPGNarrativeQuestTrackerWidget.h"
#include "Narrative/RPGNarrativePresentation.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "UI/HUD/RPGHUDLayout.h"
#include "UI/Narrative/RPGQuestRoute.h"
#include "Narrative/RPGQuestGuide.h"
#include "Manager/UIManager.h"
#include "Player/RPGPlayerState.h"
#include "GameFramework/PlayerController.h"

void URPGNarrativeQuestTrackerWidget::Configure(TSharedPtr<FRPGNarrativeQuestTracking> InModel, FGuid InCharacter, bool bInControls)
{ Model = MoveTemp(InModel); Character = InCharacter; bControls = bInControls; OptionsKey.Reset(); Render(); }
TSharedRef<SWidget> URPGNarrativeQuestTrackerWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        auto* Page = WidgetTree->ConstructWidget<UVerticalBox>();
        if (bControls)
        {
            WidgetTree->RootWidget = Page;
            Quests = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("TrackedQuestOptions")); Page->AddChildToVerticalBox(Quests);
            auto Button = [&](const TCHAR* Name, const FText& Label)
            {
                auto* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
                auto* T = WidgetTree->ConstructWidget<UTextBlock>(); T->SetText(Label); B->SetContent(T); Page->AddChildToVerticalBox(B); return B;
            };
            TrackButton = Button(TEXT("TrackQuest"), NSLOCTEXT("RPGNarrative", "TrackQuest", "선택한 의뢰 추적"));
            ClearButton = Button(TEXT("UntrackQuest"), NSLOCTEXT("RPGNarrative", "UntrackQuest", "의뢰 추적 해제"));
            TrackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::TrackSelected);
            ClearButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ClearTracking);
        }
        else
        {
            auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(); WidgetTree->RootWidget = Canvas;
            auto* Width = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TrackedQuestCard"));
            auto* Border = WidgetTree->ConstructWidget<UBorder>(); Border->SetPadding(FMargin(12.f));
            auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
            Scroll->AddChild(Page); Border->SetContent(Scroll);
            Border->SetBrushColor(RPGHUDLayout::PanelColor()); Width->SetContent(Border);
            auto* CanvasSlot = Canvas->AddChildToCanvas(Width);
            RPGHUDLayout::PlaceRightCard(*Width, *CanvasSlot, false);
            Route = MakeShared<FRPGQuestRoute>();
            Heading = WidgetTree->ConstructWidget<UTextBlock>();
            Page->AddChildToVerticalBox(Heading);
            Heading->SetAutoWrapText(true);
            auto HeaderFont = Heading->GetFont(); HeaderFont.Size = 15; Heading->SetFont(HeaderFont);
            Notice = WidgetTree->ConstructWidget<UTextBlock>();
            Notice->SetJustification(ETextJustify::Center); Notice->SetWrapTextAt(640.f);
            Notice->SetColorAndOpacity(RPGHUDLayout::HeadingColor());
            auto AlertFont = Notice->GetFont(); AlertFont.Size = 18; Notice->SetFont(AlertFont);
            auto* Banner = WidgetTree->ConstructWidget<UBorder>();
            Banner->SetBrushColor(RPGHUDLayout::PanelColor()); Banner->SetPadding(FMargin(20,9));
            Banner->SetContent(Notice);
            auto* Toast = Canvas->AddChildToCanvas(Banner);
            Toast->SetAnchors(FAnchors(.5f,0.f)); Toast->SetAlignment(FVector2D(.5,0));
            Toast->SetPosition(FVector2D(0,100)); Toast->SetAutoSize(true);
            SetVisibility(ESlateVisibility::SelfHitTestInvisible); SetIsFocusable(false);
        }
        Summary = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TrackedQuestSummary"));
        Summary->SetAutoWrapText(true); Page->AddChildToVerticalBox(Summary);
        if (!bControls)
        {
            auto Font = Summary->GetFont(); Font.Size = 18; Summary->SetFont(Font);
            Summary->SetColorAndOpacity(FLinearColor(1.f,.96f,.84f));
            auto AddLine = [&](int32 Size, FLinearColor Color)
            {
                auto* Line = WidgetTree->ConstructWidget<UTextBlock>(); Page->AddChildToVerticalBox(Line);
                Font.Size = Size; Line->SetFont(Font); Line->SetAutoWrapText(true); Line->SetColorAndOpacity(Color);
                return Line;
            };
            Destination = AddLine(14, FLinearColor(.52f,.92f,.86f));
            Details = AddLine(13, RPGHUDLayout::BodyColor());
        }
    }
    Render(); return Super::RebuildWidget();
}
void URPGNarrativeQuestTrackerWidget::Render()
{
    if (!Summary) return;
    FRPGNarrativeTrackingContext Current;
    const bool Valid = Model && Model->Context(Current) && (!bControls || Current.Character == Character);
    const bool Readable = Valid && Current.bReadable;
    if (bControls && Quests)
    {
        TArray<FString> Ids, Options;
        if (Readable) for (const auto& Q : Current.Quests) if (Q.Status != ERPGQuestStatus::Completed)
        {
            Ids.Add(Q.QuestId); Options.Add(FString::Printf(TEXT("%d. %s"), Ids.Num(), *FRPGNarrativePresentation::QuestHeading(Q).ToString()));
        }
        const FString Key = Valid ? Current.Character.ToString() + Current.Endpoint + Current.Account + FString::Join(Ids, TEXT("\n")) + FString::Join(Options, TEXT("\n")) : FString();
        if (!OptionsKey.Equals(Key, ESearchCase::CaseSensitive))
        {
            const int32 Index = Quests->GetSelectedIndex(); const FString Previous = CandidateIds.IsValidIndex(Index) ? CandidateIds[Index] : FString();
            Quests->ClearOptions(); CandidateIds = MoveTemp(Ids); for (const auto& Option : Options) Quests->AddOption(Option);
            const int32 Selected = CandidateIds.IndexOfByPredicate([&](const auto& Id) { return Id.Equals(Previous, ESearchCase::CaseSensitive); });
            if (!CandidateIds.IsEmpty()) Quests->SetSelectedIndex(Selected == INDEX_NONE ? 0 : Selected);
            OptionsKey = Key;
        }
        TrackButton->SetIsEnabled(Readable && !CandidateIds.IsEmpty()); Quests->SetIsEnabled(Readable);
    }
    FRPGQuestProgress Quest;
    const bool Tracked = Readable && Model->Read(Quest);
    if (ClearButton) ClearButton->SetIsEnabled(Tracked);
    FText Text;
    if (Tracked && bControls)
    {
        TArray<FText> Lines{FRPGNarrativePresentation::QuestHeading(Quest)};
        if (Quest.Status == ERPGQuestStatus::ReadyToReport)
            Lines.Add(NSLOCTEXT("RPGNarrative", "TrackerReport", "목표를 달성했습니다. 의뢰를 보고해 주세요."));
        else if (Quest.Objectives.IsEmpty())
            Lines.Add(FText::Format(NSLOCTEXT("RPGNarrative", "TrackerLegacy", "완료한 목표 {0}개"), FText::AsNumber(Quest.CompletedObjectives.Num())));
        else for (int32 I = 0; I < Quest.Objectives.Num(); ++I) Lines.Add(FRPGNarrativePresentation::ObjectiveLine(Quest.Objectives[I], I));
        Text = FText::Join(FText::FromString(TEXT("\n")), Lines);
    }
    else if (bControls) Text = Readable ? NSLOCTEXT("RPGNarrative", "TrackerEmpty", "추적할 진행 중 의뢰를 선택해 주세요.")
        : NSLOCTEXT("RPGNarrative", "TrackerUnreadable", "현재 캐릭터의 이야기 진도를 확인해 주세요.");
    if (bControls) { Summary->SetText(Text); return; }
    auto* PC = GetOwningPlayer();
    if (PC && Route)
    {
        if (Model) Model->WorldRoute = Route;
        Route->Update(*PC, Tracked ? &Quest : nullptr, Current, Model && !Model->IsMuted());
        if (Readable)
            if (const auto* State = PC->GetPlayerState<ARPGPlayerState>())
            {
                FGuid Owner;
                const auto Reward = State->GetRewardDeliveryNotice();
                if (Reward.bApplied && FGuid::Parse(State->GetBackendCharacterId(), Owner) && Owner == Current.Character
                    && Reward.DungeonSessionId == State->GetBackendDungeonSessionId())
                    Model->Reward(Reward.DungeonSessionId,Reward.InventoryQuantity,Reward.MailQuantity);
            }
    }
    const bool bCompact = Model && Model->bCompact;
    const FString Alert = Readable ? Model->Notice() : FString();
    if (auto* Banner = Notice->GetParent())
    {
        if (Alert.IsEmpty()) Banner->SetVisibility(ESlateVisibility::Collapsed);
        else if (Banner->GetVisibility() == ESlateVisibility::Collapsed || Notice->GetText().ToString() != Alert)
        {
            Notice->SetText(FText::FromString(Alert));
            Banner->SetVisibility(ESlateVisibility::HitTestInvisible);
            // NativeTick runs after Slate's layout pass. Size the auto-sized slot before this frame's paint.
            Banner->ForceLayoutPrepass();
        }
    }
    const bool bOffer = Readable && Route && !Route->Offer.IsEmpty();
    const bool bShow = (Tracked || bOffer) && (!PC || PC->GetPawn());
    if (auto* Card = WidgetTree->FindWidget(TEXT("TrackedQuestCard")))
        Card->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (!Tracked && !bOffer) { Summary->SetText(FText::GetEmpty()); return; }
    using namespace RPGQuestGuide;
    const bool bSide = Tracked && Quest.Category == ERPGQuestCategory::Side;
    Heading->SetColorAndOpacity(bSide ? FLinearColor(.45f,.88f,1.f) : RPGHUDLayout::HeadingColor());
    const FString Title = Tracked ? Kind(Quest.Category) + TEXT("  ·  ") + Quest.Title.ToString() : TEXT("!  개인 의뢰 수락 가능");
    Heading->SetText(FText::FromString(Title));
    Summary->SetText(FText::FromString(Tracked ? RPGQuestGuide::Summary(Quest) : Route->Offer));
    Summary->SetVisibility(bCompact ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    Destination->SetText(FText::FromString(Route ? Route->Direction : FString()));
    Destination->SetVisibility(bCompact ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    int32 Locks = 0;
    for (const auto& Goal : Quest.Objectives) Locks += !Goal.bCompleted && Locked(Quest, Goal) ? 1 : 0;
    FString Footer = TEXT("[J] 개인 의뢰");
    if (Tracked && !Quest.Objectives.IsEmpty())
        Footer += FString::Printf(TEXT("   완료 %d/%d"), Quest.CompletedObjectives.Num(), Quest.Objectives.Num());
    if (Locks) Footer += FString::Printf(TEXT("   잠김 %d"), Locks);
    Details->SetText(FText::FromString(Footer));
}
void URPGNarrativeQuestTrackerWidget::TrackSelected()
{
    if (!GetIsEnabled() || !Model || !Quests) return;
    const int32 Index = Quests->GetSelectedIndex();
    if (CandidateIds.IsValidIndex(Index)) Model->Track(Character, CandidateIds[Index]);
    Render();
}
void URPGNarrativeQuestTrackerWidget::ClearTracking() { if (GetIsEnabled() && Model) Model->Clear(Character); Render(); }
FText URPGNarrativeQuestTrackerWidget::GetDisplayedTracking() { Render(); return Summary ? Summary->GetText() : FText::GetEmpty(); }
void URPGNarrativeQuestTrackerWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{ Super::NativeTick(Geometry, DeltaTime); Elapsed += DeltaTime; if (Elapsed >= .15f) { Elapsed = 0.f; Render(); } }
void URPGNarrativeQuestTrackerWidget::NativeDestruct() { Model.Reset(); Super::NativeDestruct(); }

int32 URPGNarrativeQuestTrackerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
    int32 Top = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
    auto* PC = GetOwningPlayer();
    if (Route && PC && PC->GetPawn() && !UUIManager::Get(PC)->HasUIOpen())
    {
        Route->PaintWorld(Geometry,Elements,Top+1,*PC);
        Top += 8;
    }
    return Top;
}
