#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Inventory/Projection/RPGItemRarityTooltip.h"

#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGItemRarityTooltipTest, "ProjectRPG.Item.Rarity.Tooltip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGItemRarityTooltipTest::RunTest(const FString& Parameters)
{
	UTextBlock* Host = NewObject<UTextBlock>();
	FRPGItemTooltipContent Content;
	Content.Name = FText::FromString(TEXT("Test item"));
	Content.Type = FText::FromString(TEXT("Gloves"));
	Content.Sections.Attributes = FText::FromString(TEXT("Attack: 8"));
	Content.Sections.Enhancement = FText::FromString(TEXT("Enhancement: +2"));
	Content.Sections.Effects = FText::FromString(TEXT("Cooldown reduction +5%"));
	Content.Sections.Conditions = FText::FromString(TEXT("Quantity: 2"));
	Content.Icon = NewObject<UTexture2D>();
	TSet<FString> Colors;
	for (const ERPGItemRarity Rarity : {ERPGItemRarity::Common, ERPGItemRarity::Uncommon,
		ERPGItemRarity::Rare, ERPGItemRarity::Epic, ERPGItemRarity::Unique, ERPGItemRarity::Legendary})
	{
		Content.Rarity = Rarity;
		RPGItemRarityTooltip::Apply(*Host, Content, FText::FromString(TEXT("Right-click to equip")));
		const auto* Frame = Cast<UBorder>(Host->GetToolTip());
		const auto* Size = Frame ? Cast<USizeBox>(Frame->GetContent()) : nullptr;
		const auto* Panel = Size ? Cast<UBorder>(Size->GetContent()) : nullptr;
		const auto* Lines = Panel ? Cast<UVerticalBox>(Panel->GetContent()) : nullptr;
		const auto* Header = Lines ? Cast<UHorizontalBox>(Lines->GetChildAt(0)) : nullptr;
		const auto* IconFrame = Header ? Cast<UBorder>(Header->GetChildAt(0)) : nullptr;
		const auto* IconSize = IconFrame ? Cast<USizeBox>(IconFrame->GetContent()) : nullptr;
		const auto* Icon = IconSize ? Cast<UImage>(IconSize->GetContent()) : nullptr;
		const auto* Title = Header ? Cast<UVerticalBox>(Header->GetChildAt(1)) : nullptr;
		const auto* Name = Title ? Cast<UTextBlock>(Title->GetChildAt(0)) : nullptr;
		const auto* Type = Title ? Cast<UTextBlock>(Title->GetChildAt(1)) : nullptr;
		if (!TestNotNull(TEXT("Header item name"), Name) || !TestNotNull(TEXT("Header grade and equipment type"), Type)
			|| !TestNotNull(TEXT("Header icon"), Icon)) return false;
		TestTrue(TEXT("Rarity colors the item name"), Name->GetText().EqualTo(Content.Name));
		TestTrue(TEXT("Item type has the same grade metadata in the accessible text"),
			Host->GetToolTipText().ToString().Contains(Type->GetText().ToString()));
		TestTrue(TEXT("The header uses the authored item texture"), Icon->GetBrush().GetResourceObject() == Content.Icon.Get());
		const FString Plain = Host->GetToolTipText().ToString();
		const int32 Attack = Plain.Find(TEXT("Attack: 8"));
		const int32 Growth = Plain.Find(TEXT("Enhancement: +2"));
		const int32 Effect = Plain.Find(TEXT("Cooldown reduction +5%"));
		const int32 Conditions = Plain.Find(TEXT("Quantity: 2"));
		TestTrue(TEXT("Attributes, growth, effects, conditions and controls appear in order"),
			Attack >= 0 && Attack < Growth && Growth < Effect && Effect < Conditions && Conditions < Plain.Find(TEXT("Right-click")));
		Colors.Add(Name->GetColorAndOpacity().GetSpecifiedColor().ToString());
	}
	TestEqual(TEXT("All six rarities have distinct colors"), Colors.Num(), 6);
	Content.Rarity = ERPGItemRarity::Unknown;
	RPGItemRarityTooltip::Apply(*Host, Content);
	TestFalse(TEXT("Unresolved definition clears the previous grade"), Host->GetToolTipText().ToString().Contains(TEXT("Legendary")));
	RPGItemRarityTooltip::Apply(*Host, {});
	TestNull(TEXT("Empty slots remove the custom tooltip"), Host->GetToolTip());
	TestTrue(TEXT("Empty slots clear previous details"), Host->GetToolTipText().IsEmpty());
	return true;
}

#endif
