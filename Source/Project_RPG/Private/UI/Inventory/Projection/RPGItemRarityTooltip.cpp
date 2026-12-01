#include "UI/Inventory/Projection/RPGItemRarityTooltip.h"

#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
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

UBorder* MakePanel(UObject& Owner, const FLinearColor Color, const FMargin Padding = FMargin(0.f))
{
	UBorder* Panel = NewObject<UBorder>(&Owner);
	Panel->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	Panel->SetBrushColor(Color);
	Panel->SetPadding(Padding);
	return Panel;
}

UTextBlock* AddText(UVerticalBox& Parent, const FText& Text, const FLinearColor Color,
	const int32 Size, const float Wrap, const bool bBold = false)
{
	UTextBlock* Label = NewObject<UTextBlock>(&Parent);
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
	Label->SetText(Text);
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetWrapTextAt(Wrap);
	Parent.AddChildToVerticalBox(Label);
	return Label;
}

void AddDivider(UVerticalBox& Lines, const FLinearColor Color)
{
	USizeBox* Rule = NewObject<USizeBox>(&Lines);
	Rule->SetHeightOverride(1.f);
	Rule->SetContent(MakePanel(*Rule, Color));
	Lines.AddChildToVerticalBox(Rule)->SetPadding(FMargin(0.f, 8.f));
}
}

void RPGItemRarityTooltip::Apply(UWidget& Host, const FRPGItemTooltipContent& Content,
	const FText& Actions, const FText& Status)
{
	const FText LineBreak = FText::FromString(TEXT("\n"));
	const FRarityStyle Style = GetRarityStyle(Content.Rarity);
	TArray<FText> Meta;
	if (!Style.Label.IsEmpty()) Meta.Add(Style.Label);
	if (!Content.Type.IsEmpty()) Meta.Add(Content.Type);
	const FText TypeLine = FText::Join(FText::FromString(TEXT("  ·  ")), Meta);
	TArray<FText> TextParts;
	const FText Instance = Content.Sections.ToText();
	for (const FText* Part : {&Content.Name, &TypeLine, &Content.Description, &Instance, &Status, &Actions})
	{
		if (!Part->IsEmpty()) TextParts.Add(*Part);
	}
	const FText PlainText = FText::Join(LineBreak, TextParts);
	if (Content.Name.IsEmpty())
	{
		if (Host.GetToolTip()) Host.SetToolTip(nullptr);
		Host.SetToolTipText(PlainText);
		return;
	}
	if (Host.GetToolTip() && Host.GetToolTipText().EqualTo(PlainText)) return;
	Host.SetToolTipText(PlainText);

	const FLinearColor Accent = FLinearColor::FromSRGBColor(Style.Color);
	const FLinearColor Divider(.16f, .12f, .089f);
	const FLinearColor MainText(.83f, .84f, .86f);
	const FLinearColor MutedText(.54f, .58f, .64f);
	UBorder* Frame = MakePanel(Host, Divider, FMargin(1.f, 2.f, 1.f, 1.f));
	USizeBox* Size = NewObject<USizeBox>(Frame);
	Size->SetWidthOverride(338.f);
	Frame->SetContent(Size);
	UBorder* Panel = MakePanel(*Size, FLinearColor(.023f, .029f, .041f), FMargin(13.f, 11.f));
	Size->SetContent(Panel);
	UVerticalBox* Lines = NewObject<UVerticalBox>(Panel);
	Panel->SetContent(Lines);
	UHorizontalBox* Header = NewObject<UHorizontalBox>(Lines);
	Lines->AddChildToVerticalBox(Header);
	if (!Content.Icon.IsNull())
	{
		UBorder* IconFrame = MakePanel(*Header, Accent * .30f, FMargin(1.f));
		USizeBox* IconSize = NewObject<USizeBox>(IconFrame);
		IconSize->SetWidthOverride(40.f);
		IconSize->SetHeightOverride(40.f);
		IconFrame->SetContent(IconSize);
		UImage* Icon = NewObject<UImage>(IconSize);
		IconSize->SetContent(Icon);
		Icon->SetBrushFromSoftTexture(Content.Icon);
		UHorizontalBoxSlot* IconSlot = Header->AddChildToHorizontalBox(IconFrame);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		IconSlot->SetVerticalAlignment(VAlign_Top);
	}
	UVerticalBox* Title = NewObject<UVerticalBox>(Header);
	Header->AddChildToHorizontalBox(Title);
	const float TitleWrap = Content.Icon.IsNull() ? 308.f : 256.f;
	AddText(*Title, Content.Name, Accent, 15, TitleWrap, true);
	if (!TypeLine.IsEmpty()) AddText(*Title, TypeLine, MutedText, 10, TitleWrap);

	const auto AddSection = [&](const FText& Text, const FLinearColor Color, const bool bBold = false)
	{
		if (Text.IsEmpty()) return;
		AddDivider(*Lines, Divider);
		AddText(*Lines, Text, Color, 10, 308.f, bBold);
	};
	AddSection(Content.Description, MainText);
	AddSection(Content.Sections.Attributes, MainText);
	if (!Content.Sections.Enhancement.IsEmpty())
	{
		if (Content.Sections.Attributes.IsEmpty()) AddDivider(*Lines, Divider);
		AddText(*Lines, Content.Sections.Enhancement, Accent, 10, 308.f, true);
	}
	AddSection(Content.Sections.Effects, FLinearColor(.49f, .85f, .71f), true);
	AddSection(Content.Sections.Conditions, MutedText);
	AddSection(Status, FLinearColor(.96f, .68f, .37f), true);
	AddSection(Actions, MutedText);

	Host.SetToolTip(Frame);
}
