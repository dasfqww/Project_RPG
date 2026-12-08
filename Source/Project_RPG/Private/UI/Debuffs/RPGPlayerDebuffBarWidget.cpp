#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"

#include "UI/Debuffs/RPGDebuffIconWidget.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr int32 PartyColumns = 6;
	constexpr float PartyCellWidth = 36.f;
	constexpr float PartyCellHeight = 50.f;
	constexpr float PartyCellGap = 4.f;
	constexpr double ExpiryWarningSeconds = 3.;
}

void URPGPlayerDebuffBarWidget::UnbindController()
{
	if (auto* PC = BoundController.Get()) PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::OnOwningPawnChanged);
	BoundController.Reset();
}
void URPGPlayerDebuffBarWidget::SetDebuffSource(UAbilitySystemComponent* Value)
{
	if (bExternalPresentation) ResetDisplayed();
	bExternalPresentation = false;
	bAutoBindOwningPawn = false; UnbindController();
	if (Source.Get() != Value || TargetSource.IsValid()) ResetDisplayed();
	TargetSource.Reset(); Source = Value; RefreshPresentation();
}
void URPGPlayerDebuffBarWidget::SetTargetDebuffSource(URPGTargetDebuffComponent* Value)
{
	if (!bExternalPresentation && !bAutoBindOwningPawn && !Source.IsValid() && TargetSource.Get() == Value) return;
	if (bExternalPresentation) ResetDisplayed();
	bExternalPresentation = false;
	bAutoBindOwningPawn = false; UnbindController();
	if (TargetSource.Get() != Value || Source.IsValid()) ResetDisplayed();
	Source.Reset(); TargetSource = Value; RefreshPresentation();
}
void URPGPlayerDebuffBarWidget::SetExternalPresentation(const TArray<FRPGHUDDebuff>& Current, bool bResetOrder)
{
	if (!bExternalPresentation || bResetOrder) ResetDisplayed();
	bExternalPresentation = true; bAutoBindOwningPawn = false;
	UnbindController(); Source.Reset(); TargetSource.Reset();
	Displayed = RPGDebuffPresentation::StableOrder(Current, Displayed);
	ApplyPresentation();
}
void URPGPlayerDebuffBarWidget::FollowOwner()
{
	auto* PC = GetOwningPlayer();
	if (!PC || !PC->IsLocalController()) { UnbindController(); Source.Reset(); return; }
	if (BoundController.Get() != PC)
	{
		UnbindController(); BoundController = PC;
		PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnOwningPawnChanged);
	}
	APawn* Pawn = PC->GetPawn();
	auto* Next = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn, true);
	if (Next && Next->GetAvatarActor() != Pawn) Next = nullptr;
	if (Source.Get() != Next) { Source = Next; ResetDisplayed(); }
}
void URPGPlayerDebuffBarWidget::OnOwningPawnChanged(APawn*, APawn*) { FollowOwner(); RefreshPresentation(); }
void URPGPlayerDebuffBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (bAutoBindOwningPawn) FollowOwner();
	RefreshPresentation();
}
void URPGPlayerDebuffBarWidget::NativeDestruct()
{
	UnbindController(); Source.Reset(); TargetSource.Reset(); ResetDisplayed(); ApplyPresentation();
	Super::NativeDestruct();
}
void URPGPlayerDebuffBarWidget::BeginDestroy() { UnbindController(); Source.Reset(); TargetSource.Reset(); Super::BeginDestroy(); }
void URPGPlayerDebuffBarWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	RefreshElapsed += DeltaSeconds;
	if (RefreshElapsed < .1f) return;
	RefreshElapsed = 0.f;
	if (bAutoBindOwningPawn) FollowOwner();
	RefreshPresentation();
}
void URPGPlayerDebuffBarWidget::RefreshPresentation()
{
	if (bExternalPresentation) { ApplyPresentation(); return; }
	const auto* World = GetWorld();
	const auto Current = TargetSource.IsValid() ? TargetSource->ReadPresentation() : RPGDebuffPresentation::Read(Source.Get(), World ? World->GetTimeSeconds() : 0.);
	Displayed = RPGDebuffPresentation::StableOrder(Current, Displayed);
	ApplyPresentation();
}
TSharedRef<SWidget> URPGPlayerDebuffBarWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		DebuffList = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DebuffList"));
		if (bPartyLayout)
		{
			auto* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
			WidgetTree->RootWidget = Rows;
			Rows->AddChildToVerticalBox(DebuffList)->SetHorizontalAlignment(HAlign_Left);
			DebuffListOverflow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DebuffListOverflow"));
			auto* Second = Rows->AddChildToVerticalBox(DebuffListOverflow);
			Second->SetHorizontalAlignment(HAlign_Left); Second->SetPadding(FMargin(0,2,0,0));
			DebuffListOverflow->SetVisibility(ESlateVisibility::Collapsed);
		}
		else WidgetTree->RootWidget = DebuffList;
		const int32 Count = int32(ERPGHUDDebuffKind::Count);
		CellPool.SetNum(Count); TimerPool.SetNum(Count); StackPool.SetNum(Count);
		IconSizePool.SetNum(Count); IconPool.SetNum(Count);
	}
	bResetVisualState = true; ApplyPresentation();
	return Super::RebuildWidget();
}
void URPGPlayerDebuffBarWidget::ApplyPresentation()
{
	if (!DebuffList || !WidgetTree) return;
	const TArray<FEntry> Previous = bResetVisualState ? TArray<FEntry>{} : Entries;
	bool bChanged = bResetVisualState || Entries.Num() != Displayed.Num();
	bResetVisualState = false;
	if (!bChanged) for (int32 I = 0; I < Entries.Num(); ++I) bChanged |= Entries[I].Kind != Displayed[I].Kind;
	if (bChanged)
	{
		DebuffList->ClearChildren(); Entries.Reset();
		if (DebuffListOverflow) DebuffListOverflow->ClearChildren();
		const FMargin CellPadding(0,0,bPartyLayout ? PartyCellGap : 5.f,0);
		for (const auto& Item : Displayed)
		{
			const int32 Index = int32(Item.Kind);
			if (!CellPool.IsValidIndex(Index)) continue;
			UHorizontalBox* Row = DebuffListOverflow && Entries.Num() >= PartyColumns ? DebuffListOverflow.Get() : DebuffList.Get();
			if (CellPool[Index])
			{
				auto* CellSlot = Row->AddChildToHorizontalBox(CellPool[Index]);
				CellSlot->SetPadding(CellPadding); CellSlot->SetVerticalAlignment(VAlign_Top);
				Entries.Add({Item.Kind}); continue;
			}
			const FString Suffix = FString::FromInt(int32(Item.Kind));
			auto* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(TEXT("DebuffCell_") + Suffix));
			Box->SetWidthOverride(bPartyLayout ? PartyCellWidth : 42.f); Box->SetHeightOverride(bPartyLayout ? PartyCellHeight : 58.f);
			Box->SetToolTipText(RPGDebuffPresentation::Name(Item.Kind));
			auto* Column = WidgetTree->ConstructWidget<UVerticalBox>(); Box->AddChild(Column);
			auto* Icon = WidgetTree->ConstructWidget<URPGDebuffIconWidget>(URPGDebuffIconWidget::StaticClass(), FName(TEXT("DebuffIcon_") + Suffix));
			Icon->SetKind(Item.Kind);
			auto* IconSize = WidgetTree->ConstructWidget<USizeBox>(); IconSize->SetWidthOverride(36); IconSize->SetHeightOverride(36);
			auto* Picture = WidgetTree->ConstructWidget<UOverlay>(); IconSize->AddChild(Picture);
			auto* PictureSlot = Picture->AddChildToOverlay(Icon);
			PictureSlot->SetHorizontalAlignment(HAlign_Fill); PictureSlot->SetVerticalAlignment(VAlign_Fill);
			auto* Stack = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(TEXT("DebuffStack_") + Suffix));
			auto StackFont = Stack->GetFont(); StackFont.Size = 11; Stack->SetFont(StackFont);
			Stack->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.95f,.8f)));
			Stack->SetShadowColorAndOpacity(FLinearColor::Black); Stack->SetShadowOffset(FVector2D(1,1));
			Stack->SetVisibility(ESlateVisibility::Collapsed);
			auto* Badge = WidgetTree->ConstructWidget<UBorder>();
			Badge->SetBrushColor(FLinearColor(.009f,.009f,.014f,.96f)); Badge->SetPadding(FMargin(2,0,2,0));
			Badge->SetContent(Stack); Badge->SetVisibility(ESlateVisibility::Collapsed);
			auto* BadgeSlot = Picture->AddChildToOverlay(Badge); BadgeSlot->SetHorizontalAlignment(HAlign_Right);
			BadgeSlot->SetVerticalAlignment(VAlign_Top); BadgeSlot->SetPadding(FMargin(0,1,1,0));
			auto* IconSlot = Column->AddChildToVerticalBox(IconSize); IconSlot->SetHorizontalAlignment(HAlign_Center);
			auto* Time = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(TEXT("DebuffTime_") + Suffix));
			auto Font = Time->GetFont(); Font.Size = 12; Time->SetFont(Font);
			Time->SetJustification(ETextJustify::Center); Time->SetColorAndOpacity(FSlateColor(FLinearColor(.95f,.96f,1.f)));
			Time->SetShadowColorAndOpacity(FLinearColor::Black); Time->SetShadowOffset(FVector2D(1,1));
			auto* TimePlate = WidgetTree->ConstructWidget<UBorder>();
			TimePlate->SetBrushColor(FLinearColor(.008f,.01f,.016f,.9f)); TimePlate->SetPadding(FMargin(1,0,1,0));
			TimePlate->SetContent(Time);
			auto* TextSlot = Column->AddChildToVerticalBox(TimePlate); TextSlot->SetHorizontalAlignment(HAlign_Fill); TextSlot->SetPadding(FMargin(0,1,0,0));
			auto* CellSlot = Row->AddChildToHorizontalBox(Box); CellSlot->SetPadding(CellPadding); CellSlot->SetVerticalAlignment(VAlign_Top);
			CellPool[Index] = Box; TimerPool[Index] = Time; StackPool[Index] = Stack;
			IconSizePool[Index] = IconSize; IconPool[Index] = Icon;
			Entries.Add({Item.Kind});
		}
		if (DebuffListOverflow)
			DebuffListOverflow->SetVisibility(DebuffListOverflow->GetChildrenCount() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	// Fit the actual allotted player slot, not its pre-layout CanvasPanelSlot
	// defaults. Leave the authored anchors/offsets intact. The compact target
	// and party hosts already provide their own scale boxes.
	float RowWidth = 390.f;
	if (bAutoBindOwningPawn && Cast<UCanvasPanelSlot>(Slot))
	{
		const FVector2D Allotted = GetCachedGeometry().GetLocalSize();
		if (Allotted.X >= 32. && Allotted.Y >= 8.)
		{
			RowWidth = FMath::Min(RowWidth, float(Allotted.X));
			// Keep the row's bottom edge above the mana bar even if the
			// authored slot is shorter than the icon and timer together.
			const FVector2D Translation(0., -FMath::Max(0., 58. - Allotted.Y));
			if (!DebuffList->GetRenderTransform().Translation.Equals(Translation))
				DebuffList->SetRenderTranslation(Translation);
		}
	}
	const float CellWidth = bPartyLayout ? PartyCellWidth : FMath::Max(1.f, FMath::Min(42.f, RowWidth / FMath::Max(1, Displayed.Num()) - 5.f));
	for (const auto& Item : Displayed)
	{
		const int32 Index = int32(Item.Kind);
		if (!CellPool.IsValidIndex(Index)) continue;
		if (CellPool[Index] && (bChanged || !FMath::IsNearlyEqual(CellPool[Index]->GetWidthOverride(), CellWidth)))
		{
			CellPool[Index]->SetWidthOverride(CellWidth);
			if (auto* Size = IconSizePool[Index].Get())
			{
				const float IconWidth = FMath::Min(bPartyLayout ? 32.f : 36.f, CellWidth);
				Size->SetWidthOverride(IconWidth); Size->SetHeightOverride(IconWidth);
			}
			if (auto* Timer = TimerPool[Index].Get())
			{
				auto Font = Timer->GetFont();
				const int32 FontSize = CellWidth < 24.f ? 10 : 12;
				if (Font.Size != FontSize) { Font.Size = FontSize; Timer->SetFont(Font); }
			}
		}
		if (auto* Time = TimerPool[Index].Get())
		{
			const FText Text = RPGDebuffPresentation::TimeText(Item);
			if (!Time->GetText().EqualTo(Text)) Time->SetText(Text);
			Time->SetColorAndOpacity(FSlateColor(Item.bTimed && Item.RemainingSeconds <= ExpiryWarningSeconds ? FLinearColor(1.f,.69f,.22f) : FLinearColor(.95f,.96f,1.f)));
		}
		if (auto* Stack = StackPool[Index].Get())
		{
			const FText Count = FText::FromString(Item.StackCount > 99 ? FString(TEXT("99+")) : FString::FromInt(Item.StackCount));
			if (!Stack->GetText().EqualTo(Count)) Stack->SetText(Count);
			Stack->SetVisibility(Item.StackCount > 1 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			if (auto* Badge = Stack->GetParent()) Badge->SetVisibility(Stack->GetVisibility());
		}
		if (auto* Icon = IconPool[Index].Get())
		{
			const auto* Old = Previous.FindByPredicate([&](const FEntry& Entry) { return Entry.Kind == Item.Kind; });
			const bool bNew = !Old || Item.StackCount > Old->StackCount;
			Icon->SetTiming(Item.bTimed && Item.DurationSeconds > 0. ? float(Item.RemainingSeconds / Item.DurationSeconds) : 1.f,
				Item.bTimed && Item.RemainingSeconds <= ExpiryWarningSeconds, bNew);
		}
		if (auto* Entry = Entries.FindByPredicate([&](const FEntry& E) { return E.Kind == Item.Kind; })) Entry->StackCount = Item.StackCount;
	}
}
