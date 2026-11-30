#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Inventory/Projection/RPGItemRarityTooltip.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGItemRarityTooltipTest, "ProjectRPG.Item.Rarity.Tooltip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGItemRarityTooltipTest::RunTest(const FString& Parameters)
{
	UTextBlock* Host = NewObject<UTextBlock>();
	const FText Details = FText::FromString(TEXT("Test item\nQuantity: 2"));
	TSet<FString> Colors;
	for (const ERPGItemRarity Rarity : {ERPGItemRarity::Common, ERPGItemRarity::Uncommon,
		ERPGItemRarity::Rare, ERPGItemRarity::Epic, ERPGItemRarity::Unique, ERPGItemRarity::Legendary})
	{
		RPGItemRarityTooltip::Apply(*Host, Rarity, Details);
		const auto* Border = Cast<UBorder>(Host->GetToolTip());
		const auto* Lines = Border ? Cast<UVerticalBox>(Border->GetContent()) : nullptr;
		const auto* Label = Lines ? Cast<UTextBlock>(Lines->GetChildAt(0)) : nullptr;
		const auto* Body = Lines ? Cast<UTextBlock>(Lines->GetChildAt(1)) : nullptr;
		if (!TestNotNull(TEXT("Colored rarity label"), Label) || !TestNotNull(TEXT("Item details"), Body)) return false;
		TestFalse(TEXT("Rarity label is visible"), Label->GetText().IsEmpty());
		TestTrue(TEXT("Plain tooltip also contains rarity"), Host->GetToolTipText().ToString().Contains(Label->GetText().ToString()));
		TestTrue(TEXT("Existing details are preserved"), Body->GetText().EqualTo(Details));
		Colors.Add(Label->GetColorAndOpacity().GetSpecifiedColor().ToString());
	}
	TestEqual(TEXT("All six rarities have distinct colors"), Colors.Num(), 6);
	RPGItemRarityTooltip::Apply(*Host, ERPGItemRarity::Unknown, Details);
	TestNull(TEXT("An unresolved definition has no rarity widget"), Host->GetToolTip());
	TestTrue(TEXT("An unresolved definition retains its plain details"), Host->GetToolTipText().EqualTo(Details));
	RPGItemRarityTooltip::Apply(*Host, ERPGItemRarity::Unknown, FText::GetEmpty());
	TestTrue(TEXT("Empty slots clear previous details"), Host->GetToolTipText().IsEmpty());
	return true;
}

#endif
