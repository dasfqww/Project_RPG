#include "RPGEquipmentLook.h"

#include "Blueprint/UserWidget.h"
#include "Character/RPGPlayerAppearance.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RPGEquipmentLook"

void FRPGEquipmentLook::Begin(APawn* Pawn)
{
	if (!IsValid(Pawn) || !Pawn->IsLocallyControlled()) return;
	const auto* Appearance = Pawn->FindComponentByClass<URPGPlayerAppearance>();
	const auto* Palette = Pawn->FindComponentByClass<URPGPlayerPalette>();
	if (!Appearance || !Appearance->HasFaceControls() || !Palette) return;
	Target = Pawn;
	Face = Appearance->GetFace();
	Colors = Palette->GetColors();
	bFaceView = true;
	bShowEquipment = false;
	Yaw = 0.f;
}

void FRPGEquipmentLook::Commit(APawn* Pawn)
{
	if (IsEditing(Pawn) && Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled()
		&& Colors.IsValid() && Face < URPGPlayerAppearance::FaceCount)
	{
		auto* Appearance = Pawn->FindComponentByClass<URPGPlayerAppearance>();
		auto* Palette = Pawn->FindComponentByClass<URPGPlayerPalette>();
		if (Appearance && Appearance->HasFaceControls() && Palette)
		{
			Appearance->SelectFace(Face);
			Palette->SelectColors(Colors);
			Appearance->bPreviewFace = bFaceView;
		}
	}
	Cancel();
}

void FRPGEquipmentLook::Preview(USkinnedMeshComponent& Copy) const
{
	const auto* Asset = Cast<USkeletalMesh>(Copy.GetSkinnedAsset());
	if (!Asset) return;
	Colors.ApplyTo(Copy);
	// Only replace the three preset weights on the poseable copy. Blink,
	// jaw, class and worn armor use the current evaluated pose.
	// GPU skinning expects one weight for every morph even on a neutral frame.
	Copy.MorphTargetWeights.SetNumZeroed(Asset->GetMorphTargets().Num());
	const auto SetPreset = [&](FName Name, uint8 Index)
	{
		int32 WeightIndex = INDEX_NONE;
		const auto* Morph = Asset->FindMorphTargetAndIndex(Name, WeightIndex);
		if (!Morph || !Copy.MorphTargetWeights.IsValidIndex(WeightIndex)) return;
		if (Face == Index)
		{
			Copy.MorphTargetWeights[WeightIndex] = 1.f;
			Copy.ActiveMorphTargets.Add(Morph, WeightIndex);
		}
		else
		{
			Copy.MorphTargetWeights[WeightIndex] = 0.f;
			Copy.ActiveMorphTargets.Remove(Morph);
		}
	};
	SetPreset(TEXT("Preset_A"), 0);
	SetPreset(TEXT("Preset_C"), 2);
	SetPreset(TEXT("Preset_D"), 3);
}

namespace
{
	constexpr FLinearColor Gold(.85f, .70f, .47f);
	constexpr FLinearColor Umber(.019f, .014f, .014f);

	const FButtonStyle* ChoiceStyle()
	{
		// Leave room for the swatch at the equipment panel's narrowest width.
		static const FButtonStyle Style = FButtonStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"))
			.SetNormalPadding(FMargin(1.f)).SetPressedPadding(FMargin(1.f, 2.f, 1.f, 0.f));
		return &Style;
	}

	struct FSwatch
	{
		FColor Color;
		FText Name;
	};

	TSharedRef<SWidget> ColorRow(TSharedRef<FRPGEquipmentLook> Look, FText Title,
		uint8 FRPGPlayerColors::* Field, const FSwatch (&Options)[FRPGPlayerColors::ChoiceCount])
	{
		auto Row = SNew(SHorizontalBox);
		TArray<FText> Names;
		for (uint8 I = 0; I < FRPGPlayerColors::ChoiceCount; ++I)
		{
			Names.Add(Options[I].Name);
			Row->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
			[
				SNew(SButton).ButtonStyle(ChoiceStyle()).HAlign(HAlign_Fill).ContentPadding(1.f).ToolTipText(Options[I].Name)
				.ButtonColorAndOpacity(FLinearColor(.13f, .10f, .08f))
				.OnClicked_Lambda([Look, Field, I]
				{
					Look->Colors.*Field = I;
					Look->bFaceView = Field != &FRPGPlayerColors::Cloth;
					Look->bShowEquipment = false;
					return FReply::Handled();
				})
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(2.f)
					.BorderBackgroundColor_Lambda([Look, Field, I]
					{
						return FSlateColor(Look->Colors.*Field == I ? Gold : Umber);
					})
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(Options[I].Color)).Padding(0.f)
						[ SNew(SBox).HeightOverride(34.f) ]
					]
				]
			];
		}
		auto Selection = SNew(STextBlock).ColorAndOpacity(Gold).Text_Lambda([Look, Field, Names = MoveTemp(Names)]
		{
			return Names[Look->Colors.*Field];
		});
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 22.f, 2.f, 7.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(STextBlock).Text(Title) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Selection ]
			]
			+ SVerticalBox::Slot().AutoHeight()[ Row ];
	}
}

TSharedRef<SWidget> FRPGEquipmentLook::MakeControls(TSharedRef<FRPGEquipmentLook> Look, float MaxYaw)
{
	const FText Original = LOCTEXT("Original", "기본");
	const FSwatch Skin[] = {
		{{226, 177, 145}, Original}, {{248, 210, 184}, LOCTEXT("Ivory", "상아")},
		{{237, 165, 127}, LOCTEXT("Peach", "복숭아")}, {{188, 128, 90}, LOCTEXT("Sand", "모래")},
		{{144, 89, 65}, LOCTEXT("Bronze", "구릿빛")}, {{96, 59, 47}, LOCTEXT("Walnut", "호두")}
	};
	const FSwatch Hair[] = {
		{{62, 46, 42}, Original}, {{29, 28, 32}, LOCTEXT("Ink", "먹빛")},
		{{113, 66, 43}, LOCTEXT("Chestnut", "밤색")}, {{151, 66, 46}, LOCTEXT("Copper", "적갈색")},
		{{188, 147, 89}, LOCTEXT("Honey", "밀빛")}, {{162, 166, 174}, LOCTEXT("Ash", "은회색")}
	};
	const FSwatch Cloth[] = {
		{{105, 96, 89}, Original}, {{53, 52, 57}, LOCTEXT("Coal", "숯빛")},
		{{143, 58, 48}, LOCTEXT("Wine", "포도주")}, {{51, 113, 90}, LOCTEXT("Pine", "솔잎")},
		{{63, 95, 154}, LOCTEXT("Indigo", "쪽빛")}, {{170, 133, 70}, LOCTEXT("Ochre", "황토")}
	};

	auto Faces = SNew(SHorizontalBox);
	for (uint8 I = 0; I < URPGPlayerAppearance::FaceCount; ++I)
	{
		Faces->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SButton).ButtonStyle(ChoiceStyle()).HAlign(HAlign_Fill).ContentPadding(1.f)
			.OnClicked_Lambda([Look, I]
			{
				Look->Face = I;
				Look->bFaceView = true;
				Look->bShowEquipment = false;
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.HAlign(HAlign_Center).Padding(FMargin(2.f, 9.f))
				.BorderBackgroundColor_Lambda([Look, I]
				{
					return FSlateColor(Look->Face == I ? Gold : FLinearColor(.07f, .05f, .04f));
				})
				[
					SNew(STextBlock).Text(FText::AsCultureInvariant(FString::Chr(TEXT('A') + I)))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity_Lambda([Look, I] { return FSlateColor(Look->Face == I ? Umber : Gold); })
				]
			]
		];
	}

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(2.f, 0.f, 0.f, 7.f)[ SNew(STextBlock).Text(LOCTEXT("Face", "얼굴형")) ]
		+ SScrollBox::Slot()[ Faces ]
		+ SScrollBox::Slot()[ ColorRow(Look, LOCTEXT("Skin", "피부색"), &FRPGPlayerColors::Skin, Skin) ]
		+ SScrollBox::Slot()[ ColorRow(Look, LOCTEXT("Hair", "머리색"), &FRPGPlayerColors::Hair, Hair) ]
		+ SScrollBox::Slot()[ ColorRow(Look, LOCTEXT("Cloth", "기본 의상색"), &FRPGPlayerColors::Cloth, Cloth) ]
		+ SScrollBox::Slot().Padding(2.f, 22.f, 0.f, 7.f)[ SNew(STextBlock).Text(LOCTEXT("Turn", "미리보기 회전")) ]
		+ SScrollBox::Slot().Padding(2.f, 0.f)
		[
			SNew(SSlider).MinValue(-MaxYaw).MaxValue(MaxYaw).StepSize(5.f).SliderHandleColor(Gold)
			.Value_Lambda([Look] { return Look->Yaw; })
			.OnValueChanged_Lambda([Look](float Value) { Look->Yaw = Value; })
		];
}

TSharedRef<SWidget> FRPGEquipmentLook::MakeEditor(UUserWidget& Window, TSharedRef<FRPGEquipmentLook> Look)
{
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Umber).Padding(FMargin(16.f, 20.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 2.f, 22.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "외형 편집")).ColorAndOpacity(Gold)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[ MakeControls(Look, 90.f) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 10.f, 2.f, 12.f)
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text(LOCTEXT("PreviewHint", "적용하기 전에 창을 닫으면 변경 사항이 취소됩니다."))
				.ColorAndOpacity(FLinearColor(.64f, .57f, .49f))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f)
				[
					SNew(SButton).Text(LOCTEXT("Default", "기본값")).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.OnClicked_Lambda([Look]
					{
						Look->Colors = {};
						Look->Face = 1;
						Look->bShowEquipment = false;
						Look->Yaw = 0.f;
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f)
				[
					SNew(SButton).Text(LOCTEXT("Cancel", "취소")).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.OnClicked_Lambda([Look] { Look->Cancel(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f)
				[
					SNew(SButton).ButtonStyle(ChoiceStyle()).HAlign(HAlign_Fill).ContentPadding(1.f)
					.OnClicked_Lambda([Look, Weak = TWeakObjectPtr<UUserWidget>(&Window)]
					{
						Look->Commit(Weak.IsValid() ? Weak->GetOwningPlayerPawn() : nullptr);
						return FReply::Handled();
					})
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.HAlign(HAlign_Center).Padding(FMargin(2.f, 9.f)).BorderBackgroundColor(Gold)
						[
							SNew(STextBlock).Text(LOCTEXT("Apply", "적용")).ColorAndOpacity(Umber)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						]
					]
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
