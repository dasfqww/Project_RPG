#include "UI/Inventory/Projection/RPGItemRarityTooltip.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"

namespace
{
struct FRarityStyle
{
	FText Label;
	FColor Color = FColor::White;
};

FRarityStyle GetRarityStyle(const ERPGItemRarity Rarity)
{
	switch (Rarity)
	{
	case ERPGItemRarity::Common:
		return {NSLOCTEXT("RPGItemRarity", "Common", "Common"), FColor(220, 220, 220)};
	case ERPGItemRarity::Uncommon:
		return {NSLOCTEXT("RPGItemRarity", "Uncommon", "Uncommon"), FColor(108, 216, 191)};
	case ERPGItemRarity::Rare:
		return {NSLOCTEXT("RPGItemRarity", "Rare", "Rare"), FColor(113, 175, 255)};
	case ERPGItemRarity::Epic:
		return {NSLOCTEXT("RPGItemRarity", "Epic", "Epic"), FColor(188, 136, 255)};
	case ERPGItemRarity::Unique:
		return {NSLOCTEXT("RPGItemRarity", "Unique", "Unique"), FColor(255, 218, 43)};
	case ERPGItemRarity::Legendary:
		return {NSLOCTEXT("RPGItemRarity", "Legendary", "Legendary"), FColor(53, 237, 103)};
	default:
		return {};
	}
}
}

void RPGItemRarityTooltip::Apply(UWidget& Host, const ERPGItemRarity Rarity, const FText& Details)
{
	const FRarityStyle Style = GetRarityStyle(Rarity);
	if (Style.Label.IsEmpty() || Details.IsEmpty())
	{
		if (Host.GetToolTip()) Host.SetToolTip(nullptr);
		Host.SetToolTipText(Details);
		return;
	}

	// Retain the accessible plain text and use a colored rarity line in Slate.
	const FText PlainText = FText::Format(NSLOCTEXT("RPGItemRarity", "Tooltip", "{0}\n\n{1}"), Style.Label, Details);
	if (Host.GetToolTip() && Host.GetToolTipText().EqualTo(PlainText)) return;
	Host.SetToolTipText(PlainText);

	UBorder* Panel = NewObject<UBorder>(&Host);
	Panel->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Panel->SetBrushColor(FLinearColor(.018f, .022f, .03f));
	Panel->SetPadding(FMargin(12.f, 9.f));
	UVerticalBox* Lines = NewObject<UVerticalBox>(Panel);
	Panel->SetContent(Lines);

	UTextBlock* Label = NewObject<UTextBlock>(Lines);
	Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 11));
	Label->SetText(Style.Label);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(Style.Color)));
	Lines->AddChildToVerticalBox(Label)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));

	UTextBlock* Body = NewObject<UTextBlock>(Lines);
	Body->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 10));
	Body->SetText(Details);
	Body->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Body->SetWrapTextAt(380.f);
	Lines->AddChildToVerticalBox(Body);
	Host.SetToolTip(Panel);
}
