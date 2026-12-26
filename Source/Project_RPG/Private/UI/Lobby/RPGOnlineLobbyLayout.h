#pragma once

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

// Presentation only: keep named controls and their dispatch/authority guards in
// the widget. Wrappers must not replace a button's direct text child (retry UI).
namespace RPGOnlineLobbyLayout
{
	inline constexpr FLinearColor Accent(.96f, .74f, .44f);
	inline constexpr FLinearColor Secondary(.072f, .119f, .164f);
	inline constexpr FLinearColor Primary(.026f, .215f, .23f);

	inline UWrapBox* Columns(UWidgetTree& Tree, UVerticalBox& Parent, FName Name = NAME_None)
	{
		auto* Row = Tree.ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), Name);
		Row->SetInnerSlotPadding(FVector2D(16.f, 0.f));
		Row->SetHorizontalAlignment(HAlign_Center);
		Parent.AddChildToVerticalBox(Row);
		return Row;
	}

	inline UVerticalBox* Column(UWidgetTree& Tree, UWrapBox& Row, float Width)
	{
		auto* Size = Tree.ConstructWidget<USizeBox>();
		Size->SetWidthOverride(Width);
		auto* Slot = Row.AddChildToWrapBox(Size);
		Slot->SetFillSpanWhenLessThan(Width);
		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
		auto* Content = Tree.ConstructWidget<UVerticalBox>();
		Size->SetContent(Content);
		return Content;
	}

	inline UTextBlock* Text(UWidgetTree& Tree, UVerticalBox& Parent, FName Name,
		const FText& Label, int32 FontSize = 14)
	{
		auto* Result = Tree.ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Result->SetAutoWrapText(true);
		Result->SetText(Label);
		auto Font = Result->GetFont(); // Retain the existing font/fallback assets.
		Font.Size = FontSize;
		Result->SetFont(Font);
		Result->SetColorAndOpacity(FSlateColor(FLinearColor(.9f, .93f, .97f)));
		Parent.AddChildToVerticalBox(Result)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		return Result;
	}

	inline void Control(UWidgetTree& Tree, UVerticalBox& Parent, UWidget& Child)
	{
		if (auto* Picker = Cast<UComboBoxString>(&Child))
		{
			// The stock combo renders its selected value and arrow in dark ink.
			auto Style = Picker->GetWidgetStyle();
			Style.ComboButtonStyle.ButtonStyle
				.SetNormal(FSlateRoundedBoxBrush(FLinearColor(.55f, .63f, .71f), 5.f))
				.SetHovered(FSlateRoundedBoxBrush(FLinearColor(.76f, .84f, .91f), 5.f))
				.SetPressed(FSlateRoundedBoxBrush(FLinearColor(.43f, .52f, .60f), 5.f));
			Picker->SetWidgetStyle(Style);
		}
		auto* Size = Tree.ConstructWidget<USizeBox>();
		Size->SetMinDesiredHeight(44.f); // Minimum, not fixed: wrapped text may grow.
		Size->SetContent(&Child);
		Parent.AddChildToVerticalBox(Size)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}

	inline void SetControlVisibility(UWidget& Child, ESlateVisibility Visibility)
	{
		Child.SetVisibility(Visibility);
		// A collapsed child must not leave its minimum-height wrapper behind.
		if (auto* Size = Cast<USizeBox>(Child.GetParent()); Size && Size->GetContent() == &Child)
			Size->SetVisibility(Visibility);
	}

	inline UVerticalBox* Section(UWidgetTree& Tree, UVerticalBox& Parent, FName Name,
		const FText& Title, bool bFillColumn = false)
	{
		auto* Card = Tree.ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Card->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.022f, .036f, .055f), 8.f,
			FLinearColor(.09f, .135f, .17f), 1.f));
		Card->SetPadding(FMargin(20.f, 18.f, 20.f, 12.f));
		auto* CardSlot = Parent.AddChildToVerticalBox(Card);
		CardSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
		if (bFillColumn)
			CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Rows = Tree.ConstructWidget<UVerticalBox>();
		Card->SetContent(Rows);
		if (!Title.IsEmpty())
		{
			auto* Heading = Text(Tree, *Rows, FName(*(Name.ToString() + TEXT("Title"))), Title, 18);
			Heading->SetColorAndOpacity(FSlateColor(Accent));
			CastChecked<UVerticalBoxSlot>(Heading->Slot)->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
		}
		return Rows;
	}

	inline void StyleInput(UEditableTextBox& Box, int32 FontSize = 15)
	{
		auto Style = Box.GetWidgetStyle();
		Style.SetBackgroundColor(FLinearColor(.013f, .023f, .037f));
		Style.SetForegroundColor(FLinearColor::White).SetFocusedForegroundColor(FLinearColor::White);
		Style.SetPadding(FMargin(12.f, 7.f));
		Style.TextStyle.Font.Size = FontSize;
		Box.SetWidgetStyle(Style);
	}

	inline UEditableTextBox* Input(UWidgetTree& Tree, UVerticalBox& Parent, FName Name, const FText& Hint)
	{
		auto* Result = Tree.ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), Name);
		Result->SetHintText(Hint);
		StyleInput(*Result);
		Control(Tree, Parent, *Result);
		return Result;
	}

	inline void StyleButton(UButton& Button, UTextBlock& Caption)
	{
		auto Font = Caption.GetFont();
		Font.Size = 14;
		Caption.SetFont(Font);
		Caption.SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Caption.SetJustification(ETextJustify::Center);
		if (auto* ContentSlot = Cast<UButtonSlot>(Caption.Slot))
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		auto Style = Button.GetStyle();
		Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::White, 5.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(1.45f, 1.45f, 1.45f), 5.f, Accent, 1.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(.7f, .7f, .7f), 5.f));
		Button.SetBackgroundColor(Secondary);
		Style.NormalPadding = FMargin(12.f, 8.f);
		Style.PressedPadding = FMargin(12.f, 9.f, 12.f, 7.f);
		Button.SetStyle(Style);
	}

	inline UButton* Action(UWidgetTree& Tree, UVerticalBox& Parent, FName Name, const FText& Label)
	{
		auto* Result = Tree.ConstructWidget<UButton>(UButton::StaticClass(), Name);
		auto* Caption = Tree.ConstructWidget<UTextBlock>();
		Caption->SetAutoWrapText(true);
		Caption->SetText(Label);
		Result->SetContent(Caption);
		StyleButton(*Result, *Caption);
		Control(Tree, Parent, *Result);
		return Result;
	}

	inline UTextBlock* UnavailableReason(UWidgetTree& Tree, UVerticalBox& Parent, FName ActionName)
	{
		auto* Result = Text(Tree, Parent, FName(*(ActionName.ToString() + TEXT("UnavailableReason"))), FText::GetEmpty(), 12);
		Result->SetColorAndOpacity(FSlateColor(FLinearColor(.76f, .8f, .86f)));
		Result->SetVisibility(ESlateVisibility::Collapsed);
		return Result;
	}
}
