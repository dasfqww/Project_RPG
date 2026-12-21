#include "UI/Content/RPGDungeonPartyCombatWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/HUD/RPGHUDLayout.h"
#include "Components/ScrollBox.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "UI/Vitals/RPGSupportBuffBar.h"
#include "Components/HorizontalBox.h"

TSharedRef<SWidget> URPGDungeonPartyCombatWidget::RebuildWidget()
{
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Width = WidgetTree->ConstructWidget<USizeBox>();
		Width->SetWidthOverride(RPGHUDLayout::SideWidth);
		Width->SetMaxDesiredHeight(360.f);
		auto* Position = Canvas->AddChildToCanvas(Width);
		Position->SetAnchors(FAnchors(0.f, 0.f));
		Position->SetOffsets(FMargin(RPGHUDLayout::Edge, RPGHUDLayout::PartyTop, 0.f, 0.f));
		Position->SetAutoSize(true);
		auto* Card = WidgetTree->ConstructWidget<UBorder>();
		Card->SetBrushColor(RPGHUDLayout::PanelColor());
		Card->SetPadding(FMargin(12.f));
		Width->SetContent(Card);
		auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Scroll->AddChild(Content); Card->SetContent(Scroll);
		Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DungeonPartyCombatHeader"));
		Header->SetAutoWrapText(true);
		auto HeaderFont = Header->GetFont(); HeaderFont.Size = 14; Header->SetFont(HeaderFont);
		Header->SetColorAndOpacity(RPGHUDLayout::HeadingColor());
		Content->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		Rows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DungeonPartyCombatRows"));
		Content->AddChildToVerticalBox(Rows);
		NoticeFeed = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DungeonPartyCombatNotices"));
		NoticeFeed->SetAutoWrapText(true);
		auto NoticeFont = NoticeFeed->GetFont(); NoticeFont.Size = 12; NoticeFeed->SetFont(NoticeFont);
		NoticeFeed->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .88f, .65f)));
		Content->AddChildToVerticalBox(NoticeFeed)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		ScopeNote = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DungeonPartyCombatScopeNote"));
		ScopeNote->SetAutoWrapText(true);
		ScopeNote->SetText(NSLOCTEXT("RPGPartyCombat", "MembershipScopeNote", "서버 확인 정보를 표시합니다. 유예 경과만으로 탈퇴·보상 제외를 확정하지 않습니다."));
		auto NoteFont = ScopeNote->GetFont(); NoteFont.Size = 12; ScopeNote->SetFont(NoteFont);
		Content->AddChildToVerticalBox(ScopeNote);
		RefreshMembers();
	}
	return Super::RebuildWidget();
}

void URPGDungeonPartyCombatWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bPresentationConstructed = true;
	RefreshMembers();
	OnPartyPresentationUpdated();
	RefreshDebuffPanels();
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void URPGDungeonPartyCombatWidget::NativeDestruct()
{
	bPresentationConstructed = false;
	Members.Reset(); Notices.Reset(); DisplayServerWorldTime = 0.0; bLastKnownRoster = true;
	for (auto& Entry : DebuffPanels)
	{
		if (Entry.Icons.IsValid()) Entry.Icons->SetExternalPresentation({}, true);
		if (Entry.Buffs.IsValid()) Entry.Buffs->SetParty({}, 0.);
		if (Entry.Panel.IsValid()) Entry.Panel->SetVisibility(ESlateVisibility::Collapsed);
		Entry.MemberSlot = INDEX_NONE;
	}
	Super::NativeDestruct();
}

void URPGDungeonPartyCombatWidget::SetPartySnapshot(const FRPGDungeonPartyCombatSnapshot& Snapshot, double ServerWorldTime)
{
	Members = Snapshot.Members;
	Notices = Snapshot.Notices;
	DisplayServerWorldTime = ServerWorldTime;
	bLastKnownRoster = !Snapshot.bHasMembershipSnapshot || Snapshot.bRosterStale || Snapshot.bHasUnconfirmedMembers;
	RefreshMembers();
	if (bPresentationConstructed)
	{
		OnPartyPresentationUpdated();
		SetIsFocusable(false);
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	RefreshDebuffPanels();
}

FText URPGDungeonPartyCombatWidget::GetPartyHeaderText() const
{
	return FText::Format(bLastKnownRoster
		? NSLOCTEXT("RPGPartyCombat", "CachedRosterHeader", "파티 전투 정보 {0}명 · 마지막 확인 포함")
		: NSLOCTEXT("RPGPartyCombat", "MembershipRosterHeader", "파티 전투 정보 {0}명 · 서버 조회 기준"), FText::AsNumber(Members.Num()));
}

TArray<FRPGDungeonPartyNotice> URPGDungeonPartyCombatWidget::GetActivePartyNotices() const
{
	TArray<FRPGDungeonPartyNotice> Active;
	if (Members.IsEmpty()) return Active;
	for (int32 Index = Notices.Num() - 1; Index >= 0 && Active.Num() < FRPGDungeonPartyCombatPresentation::MaxNotices; --Index)
	{
		if (FRPGDungeonPartyCombatPresentation::IsNoticeVisible(Notices[Index], DisplayServerWorldTime)) Active.Add(Notices[Index]);
	}
	return Active;
}

FText URPGDungeonPartyCombatWidget::GetPartyMemberText(const FRPGDungeonPartyCombatMember& Member) const
{
	return FRPGDungeonPartyCombatPresentation::MemberText(Member, DisplayServerWorldTime);
}

FText URPGDungeonPartyCombatWidget::GetPartyNoticeText(const FRPGDungeonPartyNotice& Notice) const
{
	return !Members.IsEmpty() && FRPGDungeonPartyCombatPresentation::IsNoticeVisible(Notice, DisplayServerWorldTime)
		? FRPGDungeonPartyCombatPresentation::NoticeText(Notice) : FText::GetEmpty();
}

float URPGDungeonPartyCombatWidget::GetPartyHealthFraction(const FRPGDungeonPartyCombatMember& Member) const
{
	return FRPGDungeonPartyCombatPresentation::HealthFraction(Member);
}

URPGDungeonPartyCombatWidget::FDebuffPanel URPGDungeonPartyCombatWidget::AddDebuffPanel(UVerticalBox& Parent, int32 Index, bool bDesigner)
{
	const auto Name = [Index,bDesigner](const TCHAR* Prefix)
	{
		return bDesigner ? FName(*FString::Printf(TEXT("%s%d"), Prefix, Index)) : NAME_None;
	};
	FDebuffPanel Entry;
	auto* Panel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), Name(TEXT("PartyDebuffPanel")));
	Panel->SetVisibility(ESlateVisibility::Collapsed);
	Parent.AddChildToVerticalBox(Panel)->SetPadding(FMargin(0.f, 2.f, 0.f, 2.f));
	// The party view has its own compact, icon-only strip directly beneath HP.
	// DownOnly handles unusually narrow designer cards; all twelve fit the default card.
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>(); Scale->SetStretch(EStretch::ScaleToFit); Scale->SetStretchDirection(EStretchDirection::DownOnly);
	Panel->AddChildToVerticalBox(Scale);
	auto* Icons = WidgetTree->ConstructWidget<URPGPlayerDebuffBarWidget>(URPGPlayerDebuffBarWidget::StaticClass(), Name(TEXT("PartyDebuffIcons")));
	Icons->UsePartyLayout();
	Icons->SetExternalPresentation({}, true);
	auto* Strip = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* Buffs = WidgetTree->ConstructWidget<URPGSupportBuffBar>(URPGSupportBuffBar::StaticClass(), Name(TEXT("PartyBuffIcons")));
	Buffs->SetParty({}, 0.);
	Entry.Buffs = Buffs;
	Strip->AddChildToHorizontalBox(Buffs);
	Strip->AddChildToHorizontalBox(Icons);
	if (auto* ScaleSlot = Cast<UScaleBoxSlot>(Scale->AddChild(Strip)))
	{
		ScaleSlot->SetHorizontalAlignment(HAlign_Left); ScaleSlot->SetVerticalAlignment(VAlign_Top);
	}
	auto* Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name(TEXT("PartyCleanseHint")));
	Hint->SetText(NSLOCTEXT("RPGPartyCombat", "CleanseNeeded", "정화 필요"));
	auto Font = Hint->GetFont(); Font.Size = 10; Hint->SetFont(Font);
	Hint->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.80f,.44f)));
	Hint->SetShadowColorAndOpacity(FLinearColor::Black); Hint->SetShadowOffset(FVector2D(1,1));
	Hint->SetVisibility(ESlateVisibility::Collapsed);
	Panel->AddChildToVerticalBox(Hint)->SetPadding(FMargin(0,1,0,0));
	Entry.Panel = Panel; Entry.Icons = Icons; Entry.CleanseHint = Hint;
	return Entry;
}

void URPGDungeonPartyCombatWidget::RefreshDebuffPanels()
{
	if (!WidgetTree) return;
	if (!Rows && DebuffPanels.IsEmpty())
	{
		// The selected four-slot LeftCenter WBP owns its labels and HP widgets.
		// Extend only its explicitly named row containers; arbitrary custom layouts stay untouched.
		for (int32 Index = 0; Index < 4; ++Index)
		{
			auto* Body = Cast<UVerticalBox>(GetWidgetFromName(FName(*FString::Printf(TEXT("PartyRowContent%d"), Index))));
			DebuffPanels.Add(Body ? AddDebuffPanel(*Body, Index, true) : FDebuffPanel{});
		}
	}
	for (int32 Index = 0; Index < DebuffPanels.Num(); ++Index)
	{
		auto& Entry = DebuffPanels[Index];
		if (!Entry.Panel.IsValid() || !Entry.Icons.IsValid() || !Entry.Buffs.IsValid() || !Entry.CleanseHint.IsValid()) continue;
		const auto* Member = Members.IsValidIndex(Index) ? &Members[Index] : nullptr;
		const int32 MemberSlot = Member ? Member->MemberSlot : INDEX_NONE;
		const auto Active = Member ? FRPGDungeonPartyCombatPresentation::ReadDebuffs(*Member, DisplayServerWorldTime) : TArray<FRPGHUDDebuff>{};
		Entry.Icons->SetExternalPresentation(Active, Entry.MemberSlot != MemberSlot || !Member);
		if (Member && Member->Presence == ERPGDungeonPartyPresence::ServerObserved
			&& Member->State == ERPGDungeonPartyCombatState::Alive && Member->bHasHealth)
			Entry.Buffs->SetParty(Member->Buffs, DisplayServerWorldTime);
		else
			Entry.Buffs->SetParty({}, DisplayServerWorldTime);
		Entry.MemberSlot = MemberSlot;
		Entry.Panel->SetVisibility(Active.IsEmpty() && Entry.Buffs->GetDisplayed().IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		Entry.CleanseHint->SetVisibility(Member && FRPGDungeonPartyCombatPresentation::NeedsCleanse(*Member, DisplayServerWorldTime)
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void URPGDungeonPartyCombatWidget::RefreshMembers()
{
	if (!Rows || !Header) return;
	Header->SetText(GetPartyHeaderText());
	if (MemberLabels.Num() != Members.Num())
	{
		Rows->ClearChildren();
		MemberLabels.Reset(); HealthBars.Reset(); DebuffPanels.Reset();
		for (int32 Index = 0; Index < Members.Num(); ++Index)
		{
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetAutoWrapText(true);
			auto Font = Label->GetFont(); Font.Size = 14; Label->SetFont(Font);
			Rows->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.f, 0.f, 0.f, 3.f));
			auto* Height = WidgetTree->ConstructWidget<USizeBox>(); Height->SetHeightOverride(8.f);
			auto* Bar = WidgetTree->ConstructWidget<UProgressBar>(); Height->SetContent(Bar);
			Rows->AddChildToVerticalBox(Height)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
			MemberLabels.Add(Label); HealthBars.Add(Bar);
			DebuffPanels.Add(AddDebuffPanel(*Rows, Index, false));
		}
	}
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		const auto& Member = Members[Index];
		MemberLabels[Index]->SetText(GetPartyMemberText(Member));
		const bool bIncapacitated = Member.State == ERPGDungeonPartyCombatState::Incapacitated;
		const bool bReconnecting = Member.Presence == ERPGDungeonPartyPresence::ReconnectGrace;
		MemberLabels[Index]->SetColorAndOpacity(FSlateColor(bReconnecting ? FLinearColor(1.f, .84f, .48f)
			: bIncapacitated ? FLinearColor(1.f, .63f, .56f) : FLinearColor::White));
		HealthBars[Index]->SetPercent(GetPartyHealthFraction(Member));
		HealthBars[Index]->SetFillColorAndOpacity(bIncapacitated ? FLinearColor(.65f, .15f, .12f) : FLinearColor(.13f, .65f, .36f));
		// Collapse the height wrapper too; unknown health is not an empty/dead bar.
		HealthBars[Index]->GetParent()->SetVisibility(Member.bHasHealth && !bReconnecting ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (NoticeFeed)
	{
		TArray<FText> Lines;
		for (const auto& Notice : GetActivePartyNotices())
		{
			const FText Line = GetPartyNoticeText(Notice);
			if (!Line.IsEmpty()) Lines.Add(Line);
		}
		NoticeFeed->SetText(FText::Join(FText::FromString(TEXT("\n")), Lines));
		NoticeFeed->SetVisibility(Lines.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}
