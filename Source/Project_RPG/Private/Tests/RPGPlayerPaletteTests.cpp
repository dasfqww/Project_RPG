#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Character/RPGPlayer.h"
#include "Character/RPGPlayerPalette.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "UI/Inventory/Projection/RPGEquipmentLook.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPlayerPaletteTest, "ProjectRPG.Character.PlayerPalette",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPlayerPaletteTest::RunTest(const FString&)
{
	const auto* Component = GetDefault<ARPGPlayer>()->FindComponentByClass<URPGPlayerPalette>();
	TestTrue(TEXT("Palette replicates on the player"), Component && Component->GetIsReplicated());

	constexpr int32 Count = FRPGPlayerColors::ChoiceCount;
	FRPGPlayerColors Read;
	for (uint8 Skin = 0; Skin < Count; ++Skin)
		for (uint8 Hair = 0; Hair < Count; ++Hair)
			for (uint8 Cloth = 0; Cloth < Count; ++Cloth)
			{
				const FRPGPlayerColors Colors{Skin, Hair, Cloth};
				TestTrue(TEXT("Palette round trip"), FRPGPlayerColors::TryUnpack(Colors.Pack(), Read)
					&& Read.Skin == Skin && Read.Hair == Hair && Read.Cloth == Cloth);
			}
	const uint16 Before = Read.Pack();
	for (int32 Code : {-1, Count, Count << 4, Count << 8, 0x1000, 0xffff, 0x10000})
	{
		TestFalse(TEXT("Reject invalid and reserved indices"), FRPGPlayerColors::TryUnpack(Code, Read));
		TestEqual(TEXT("Reject without changing the look"), Read.Pack(), Before);
	}

	auto* Asset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB.SKM_PlayerBaseB"));
	if (!TestNotNull(TEXT("PlayerBaseB"), Asset)) return false;
	for (const TCHAR* Name : {TEXT("M_PlayerB_Skin"), TEXT("M_PlayerB_Hair"), TEXT("M_PlayerB_Knit")})
	{
		const auto* Slot = Asset->GetMaterials().FindByPredicate([Name](const FSkeletalMaterial& Material)
		{
			return Material.MaterialInterface && Material.MaterialInterface->GetName() == Name;
		});
		TestTrue(Name, Slot && Slot->MaterialInterface->HasCustomPrimitiveData());
	}

	auto* Copy = NewObject<UPoseableMeshComponent>();
	Copy->SetSkinnedAssetAndUpdate(Asset);
	TestEqual(TEXT("Skin offset"), Copy->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("PlayerSkinTintOffset")), 0);
	TestEqual(TEXT("Hair offset"), Copy->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("PlayerHairTintOffset")), 4);
	TestEqual(TEXT("Cloth offset"), Copy->GetCustomPrimitiveDataIndexForVectorParameter(TEXT("PlayerKnitTintOffset")), 8);
	FRPGEquipmentLook Look;
	Look.Face = 0;
	Look.Preview(*Copy);
	TestEqual(TEXT("Full weight buffer from neutral pose"), Copy->MorphTargetWeights.Num(), Asset->GetMorphTargets().Num());
	int32 Warrior = INDEX_NONE, Blink = INDEX_NONE;
	auto* Shape = Asset->FindMorphTargetAndIndex(TEXT("Body_Warrior"), Warrior);
	auto* Eye = Asset->FindMorphTargetAndIndex(TEXT("Blink"), Blink);
	if (!TestTrue(TEXT("Body and expression morphs"), Shape && Eye)) return false;
	Copy->ActiveMorphTargets.Add(Shape, Warrior);
	Copy->ActiveMorphTargets.Add(Eye, Blink);
	Copy->MorphTargetWeights[Warrior] = 1.f;
	Copy->MorphTargetWeights[Blink] = .25f;
	Look.Colors = {2, 3, 4};
	for (uint8 Face : {0, 2, 3, 1})
	{
		Look.Face = Face;
		Look.Preview(*Copy);
		TestEqual(TEXT("Only one preset or neutral"), Copy->ActiveMorphTargets.Num(), Face == 1 ? 2 : 3);
		TestEqual(TEXT("Preserve build"), Copy->MorphTargetWeights[Warrior], 1.f);
		TestEqual(TEXT("Preserve blink"), Copy->MorphTargetWeights[Blink], .25f);
	}
	const auto& Data = Copy->GetCustomPrimitiveData().Data;
	TestTrue(TEXT("All three tint offsets written"), Data.Num() >= 11 && Data[0] != 0 && Data[4] != 0 && Data[8] != 0);
	FRPGPlayerColors{}.ApplyTo(*Copy);
	for (const float Value : Data) TestEqual(TEXT("Reset restores authored colors"), Value, 0.f);
	return true;
}

#endif
