#include "UI/Inventory/Projection/RPGInventoryProjectionWidget.h"
#include "RPGEquipmentPortrait.h"
#include "RPGEquipmentLook.h"
#include "Character/RPGPlayerAppearance.h"
#include "Components/NativeWidgetHost.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "RPGEquipmentStatsPanel.h"
#include "RPGInventoryArt.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Controller/RPGPlayerController.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Character.h"
#include "Item/Policy/RPGItemInventoryPolicy.h"
#include "Misc/App.h"
#include "UI/Inventory/Projection/RPGInventoryProjectionItemSlotWidget.h"
#include "UI/MVVM/RPGInventoryProjectionViewModel.h"
#include "UI/RPGConfirmationInput.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGInventoryProjectionWidget)

namespace
{
FString GetEnumDisplayName(const UEnum* Enum, const int64 Value)
{
	return Enum
		? Enum->GetDisplayNameTextByValue(Value).ToString()
		: FString::FromInt(static_cast<int32>(Value));
}

FString GetShortItemId(const FGuid& ItemId)
{
	const FString FullId = ItemId.ToString(EGuidFormats::Digits);
	return FullId.Left(8);
}

FText GetItemDisplayName(const FRPGInventoryProjectionEntry& Entry,
	const URPGInventoryProjectionViewModel* ViewModel)
{
	return ViewModel
		? ViewModel->GetItemPresentation(Entry.GetItemId()).DisplayName
		: FText::FromName(Entry.GetDefinitionId().PrimaryAssetName);
}

UBorder* MakeSlotFrame(
	UWidgetTree* Tree,
	const FString& Label,
	const bool bOccupied)
{
	UBorder* Frame = Tree->ConstructWidget<UBorder>();
	Frame->SetBrushColor(bOccupied
		? FLinearColor(0.27f, 0.16f, 0.08f, 1.f)
		: FLinearColor(0.055f, 0.075f, 0.10f, 1.f));
	Frame->SetPadding(FMargin(3.f));
	Frame->SetHorizontalAlignment(HAlign_Center);
	Frame->SetVerticalAlignment(VAlign_Center);

	UTextBlock* Text = Tree->ConstructWidget<UTextBlock>();
	Text->SetText(FText::FromString(Label));
	Text->SetJustification(ETextJustify::Center);
	Text->SetAutoWrapText(true);
	Text->SetColorAndOpacity(bOccupied
		? FSlateColor(FLinearColor(1.f, 0.82f, 0.47f))
		: FSlateColor(FLinearColor(0.55f, 0.62f, 0.69f)));
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = 10;
	Text->SetFont(Font);
	Frame->SetContent(Text);
	return Frame;
}

void FillInventoryGrid(
	UWidgetTree* Tree,
	UUniformGridPanel* Grid,
	const TArray<FRPGInventoryProjectionEntry>& Entries,
	URPGInventoryProjectionViewModel* ViewModel, EItemCategory Category)
{
	Grid->ClearChildren();
	Grid->SetMinDesiredSlotWidth(61.f);
	Grid->SetMinDesiredSlotHeight(61.f);
	Grid->SetSlotPadding(FMargin(2.f));

	constexpr int32 Columns = 10;
	const int32 SlotCount = RPGItemInventoryPolicy::SlotsPerTab;
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const int32 StorageSlot = RPGItemInventoryPolicy::FirstSlot(Category) + Index;
		const FRPGInventoryProjectionEntry* Entry = Entries.FindByPredicate(
			[StorageSlot](const FRPGInventoryProjectionEntry& Candidate)
			{ return Candidate.GetSlotIndex() == StorageSlot; });
		const FText Label = Entry
			? FText::Format(NSLOCTEXT("RPGItemUI", "InventoryCellLabel", "{0}\nx{1}\n[{2}]"),
				GetItemDisplayName(*Entry, ViewModel), FText::AsNumber(Entry->GetQuantity()),
				FText::AsNumber(Index + 1))
			: FText::GetEmpty();
		UWidget* Cell = nullptr;
		URPGInventoryProjectionItemSlotWidget* ItemCell =
			Tree->ConstructWidget<URPGInventoryProjectionItemSlotWidget>();
		if (ItemCell)
		{
			ItemCell->SetItem(Entry ? Entry->GetItemId() : FGuid(), Label, ViewModel, false, StorageSlot);
			RPGInventoryArt::ApplyBagSlotArt(Tree, ItemCell);
			Cell = ItemCell;
		}
		if (!Cell)
		{
			Cell = MakeSlotFrame(Tree, Label.ToString(), Entry != nullptr);
		}
		UUniformGridSlot* Slot = Grid->AddChildToUniformGrid(
			Cell,
			Index / Columns,
			Index % Columns);
		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
	}
}

FString GetEquipmentSlotLabel(const EEquipmentSlotType Slot)
{
	switch (Slot)
	{
	case EEquipmentSlotType::Head: return TEXT("HEAD");
	case EEquipmentSlotType::Chest: return TEXT("CHEST");
	case EEquipmentSlotType::Legs: return TEXT("LEGS");
	case EEquipmentSlotType::Feet: return TEXT("FEET");
	case EEquipmentSlotType::Hands: return TEXT("HANDS");
	case EEquipmentSlotType::Necklace: return TEXT("NECK");
	case EEquipmentSlotType::Ring_L: return TEXT("RING L");
	case EEquipmentSlotType::Ring_R: return TEXT("RING R");
	case EEquipmentSlotType::Weapon_Primary_L: return TEXT("MAIN L");
	case EEquipmentSlotType::Weapon_Primary_R: return TEXT("MAIN R");
	case EEquipmentSlotType::Weapon_Secondary_L: return TEXT("OFF L");
	case EEquipmentSlotType::Weapon_Secondary_R: return TEXT("OFF R");
	case EEquipmentSlotType::Utility_1: return TEXT("UTILITY 1");
	case EEquipmentSlotType::Utility_2: return TEXT("UTILITY 2");
	default: return TEXT("SLOT");
	}
}

template <size_t SlotCount>
void FillEquipmentColumn(
	UWidgetTree* Tree,
	UVerticalBox* Column,
	const EEquipmentSlotType (&Slots)[SlotCount],
	const TArray<FRPGInventoryProjectionEntry>& Entries,
	URPGInventoryProjectionViewModel* ViewModel)
{
	Column->ClearChildren();
	for (const EEquipmentSlotType EquipmentSlot : Slots)
	{
		const FRPGInventoryProjectionEntry* Entry = Entries.FindByPredicate(
			[EquipmentSlot](const FRPGInventoryProjectionEntry& Candidate)
			{
				return Candidate.GetSlotIndex() ==
					static_cast<int32>(EquipmentSlot);
			});
		const FText Label = Entry
			? FText::Format(NSLOCTEXT("RPGItemUI", "EquipmentCellLabel", "{0}\n{1}"),
				FText::FromString(GetEquipmentSlotLabel(EquipmentSlot)),
				GetItemDisplayName(*Entry, ViewModel))
			: FText::FromString(GetEquipmentSlotLabel(EquipmentSlot));
		USizeBox* Cell = Tree->ConstructWidget<USizeBox>();
		Cell->SetWidthOverride(84.f);
		Cell->SetHeightOverride(56.f);
		auto* ItemCell = Tree->ConstructWidget<URPGInventoryProjectionItemSlotWidget>();
		ItemCell->SetItem(Entry ? Entry->GetItemId() : FGuid(), Label, ViewModel, true,
			static_cast<int32>(EquipmentSlot));
		RPGInventoryArt::ApplyBagSlotArt(Tree, ItemCell);
		Cell->SetContent(ItemCell);
		UVerticalBoxSlot* Slot = Column->AddChildToVerticalBox(Cell);
		Slot->SetPadding(FMargin(2.f));
	}
}

void FillEquipmentSlots(
	UWidgetTree* Tree,
	UVerticalBox* Left,
	UVerticalBox* Right,
	const TArray<FRPGInventoryProjectionEntry>& Entries,
	URPGInventoryProjectionViewModel* ViewModel)
{
	constexpr EEquipmentSlotType LeftSlots[] = {
		EEquipmentSlotType::Head,
		EEquipmentSlotType::Chest,
		EEquipmentSlotType::Legs,
		EEquipmentSlotType::Feet,
		EEquipmentSlotType::Hands,
		EEquipmentSlotType::Weapon_Primary_L,
		EEquipmentSlotType::Weapon_Secondary_L};
	constexpr EEquipmentSlotType RightSlots[] = {
		EEquipmentSlotType::Necklace,
		EEquipmentSlotType::Ring_L,
		EEquipmentSlotType::Ring_R,
		EEquipmentSlotType::Weapon_Primary_R,
		EEquipmentSlotType::Weapon_Secondary_R,
		EEquipmentSlotType::Utility_1,
		EEquipmentSlotType::Utility_2};
	FillEquipmentColumn(Tree, Left, LeftSlots, Entries, ViewModel);
	FillEquipmentColumn(Tree, Right, RightSlots, Entries, ViewModel);
}

FText BuildProjectionText(
	const TArray<FRPGInventoryProjectionEntry>& Entries,
	const bool bEquipment)
{
	if (Entries.IsEmpty())
	{
		return FText::FromString(
			bEquipment
				? TEXT("No equipped records")
				: TEXT("No inventory records"));
	}

	TArray<FString> Lines;
	Lines.Reserve(Entries.Num());
	for (const FRPGInventoryProjectionEntry& Entry : Entries)
	{
		const FString Location = bEquipment
			? GetEnumDisplayName(
				StaticEnum<EEquipmentSlotType>(),
				Entry.GetSlotIndex())
			: FString::Printf(TEXT("Slot %d"), Entry.GetSlotIndex());
		Lines.Add(FString::Printf(
			TEXT("%s  |  %s  |  x%d  |  rev %lld  |  #%s"),
			*Location,
			*Entry.GetDefinitionId().ToString(),
			Entry.GetQuantity(),
			static_cast<long long>(Entry.GetRevision()),
			*GetShortItemId(Entry.GetItemId())));
	}

	return FText::FromString(FString::Join(Lines, TEXT("\n\n")));
}
}

void URPGInventoryProjectionWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Only the title text is draggable; its neighboring close button and item
	// controls keep their normal clicks.
	if (!TitleBar && WidgetTree)
	{
		TitleBar = WidgetTree->FindWidget(TEXT("TitleText"));
	}
	if (TitleBar)
	{
		TitleBar->SetVisibility(ESlateVisibility::Visible);
	}
	bCanDrag = false;

	UnbindViewModel();
	if (auto* Controller = Cast<ARPGPlayerController>(GetOwningPlayer()))
	{
		InventoryViewModel = Controller->GetInventoryProjectionViewModel();
		bOwnsInventoryViewModel = false;
	}
	else
	{
		if (!InventoryViewModel || !bOwnsInventoryViewModel)
			InventoryViewModel = NewObject<URPGInventoryProjectionViewModel>(this);
		bOwnsInventoryViewModel = true;
		InventoryViewModel->InitializeFromPlayerController(GetOwningPlayer());
	}
	if (InventoryTabButton)
	{
		if (auto* Label = Cast<UTextBlock>(InventoryTabButton->GetContent()))
			Label->SetText(NSLOCTEXT("RPGItemUI", "OpenInventory", "가방 열기"));
		InventoryTabButton->OnClicked.AddUniqueDynamic(
			this, &ThisClass::HandleInventoryTabClicked);
	}
	if (EquipmentTabButton)
	{
		if (auto* Label = Cast<UTextBlock>(EquipmentTabButton->GetContent()))
			Label->SetText(NSLOCTEXT("RPGItemUI", "OpenEquipment", "장비 열기"));
		EquipmentTabButton->OnClicked.AddUniqueDynamic(
			this, &ThisClass::HandleEquipmentTabClicked);
	}
	if (!MailTabButton && InventoryTabButton && InventoryTabButton->GetParent())
	{
		MailTabButton = WidgetTree->ConstructWidget<UButton>();
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(NSLOCTEXT("RPGItemUI", "OpenRewardMail", "우편 열기"));
		MailTabButton->SetContent(Label);
		InventoryTabButton->GetParent()->AddChild(MailTabButton);
	}
	if (MailTabButton)
	{
		MailTabButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMailTabClicked);
	}
	if (CloseWindowButton)
		CloseWindowButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestCloseWindow);
	if (!RetryLoadButton && LoadStateText)
	{
		// Independent windows no longer expose a tab bar. Recovery remains visible
		// even when an older authored navigation row is collapsed.
		UPanelWidget* Parent = LoadStateText->GetParent();
		if (Parent && Parent->CanAddMoreChildren())
		{
			RetryLoadButton = WidgetTree->ConstructWidget<UButton>();
			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetText(NSLOCTEXT("RPGItemUI", "RetryLoad", "다시 불러오기"));
			RetryLoadButton->SetContent(Label);
			Parent->AddChild(RetryLoadButton);
		}
	}
	if (RetryLoadButton)
	{
		RetryLoadButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRetryLoadClicked);
	}
	if (!InventoryRecoveryButton && CommandResultText)
	{
		auto* Parent = CommandResultText->GetParent();
		if (Parent && Parent->CanAddMoreChildren())
		{
			InventoryRecoveryButton = WidgetTree->ConstructWidget<UButton>();
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetText(NSLOCTEXT("RPGItemUI", "RetryInventoryCommand", "저장 결과 확인"));
			InventoryRecoveryButton->SetContent(Label);
			Parent->AddChild(InventoryRecoveryButton);
		}
	}
	if (InventoryRecoveryButton)
		InventoryRecoveryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleInventoryRecoveryClicked);
	if (LoadStateText) LoadStateText->SetAutoWrapText(true);
	if (CommandResultText) CommandResultText->SetAutoWrapText(true);
	SetIsFocusable(true);
	EnsureBagTabControls();
	if (InventoryGrid && WidgetTree)
	{
		// The title and selected tab already identify this bag.
		if (auto* Header = WidgetTree->FindWidget(TEXT("InventoryHeaderText")))
			Header->SetVisibility(ESlateVisibility::Collapsed);
		if (auto* Hint = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("InventoryInteractionHint"))))
		{
			Hint->SetText(NSLOCTEXT("RPGItemUI", "BagGestures",
				"드래그  이동·교환·합치기     우클릭  사용·장착     퀵슬롯으로 드래그  등록\nShift + 드래그  절반 나누기     Ctrl + 드래그  수량 선택"));
			Hint->SetAutoWrapText(true);
		}
	}
	EnsureSplitQuantityControls();
	CancelSplitQuantitySelection();
	// Authored style templates opt each window in, including equipment and mail.
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, InventoryTabButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, EquipmentTabButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, MailTabButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, RetryLoadButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, InventoryRecoveryButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, ConfirmSplitQuantityButton);
	RPGInventoryArt::ApplyBagButtonArt(WidgetTree, CancelSplitQuantityButton);

	BindViewModel();
	RefreshFromViewModel();
	// Attaching the stats panel reparents the existing window and releases its Slate children.
	InitializeEquipmentPortrait();
}

void URPGInventoryProjectionWidget::InitializeEquipmentPortrait()
{
	if (IsDesignTime() || !WidgetTree) return;

	// The authored equipment layout owns the center slot and its fallback art.
	auto* Layers = Cast<UOverlay>(WidgetTree->FindWidget(TEXT("EquipmentSilhouetteLayers")));
	if (!Layers) return;
	EquipmentLook = MakeShared<FRPGEquipmentLook>();
	RPGEquipmentStatsPanel::Attach(*this, EquipmentLook.ToSharedRef());

	if (!EquipmentPortraitImage)
	{
		EquipmentPortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EquipmentCharacterPortrait"));
		EquipmentPortraitImage->SetVisibility(ESlateVisibility::Collapsed);
		auto* PortraitSlot = Layers->AddChildToOverlay(EquipmentPortraitImage);
		PortraitSlot->SetHorizontalAlignment(HAlign_Fill);
		PortraitSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// The host survives reconstruction, but releases its Slate content.
	auto* Host = Cast<UNativeWidgetHost>(WidgetTree->FindWidget(TEXT("EquipmentFaceChoices")));
	if (!Host)
	{
		Host = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("EquipmentFaceChoices"));
		auto* SlotForFaces = Layers->AddChildToOverlay(Host);
		SlotForFaces->SetHorizontalAlignment(HAlign_Fill);
		SlotForFaces->SetVerticalAlignment(VAlign_Bottom);
		SlotForFaces->SetPadding(FMargin(3.f, 4.f));
	}
	const auto Appearance = [Weak = TWeakObjectPtr<URPGInventoryProjectionWidget>(this)]() -> URPGPlayerAppearance*
	{
		APawn* Pawn = Weak.IsValid() ? Weak->GetOwningPlayerPawn() : nullptr;
		return IsValid(Pawn) ? Pawn->FindComponentByClass<URPGPlayerAppearance>() : nullptr;
	};
	const auto Look = EquipmentLook.ToSharedRef();
	auto Choices = SNew(SHorizontalBox);
	Choices->AddSlot().AutoWidth()
	[
		SNew(SButton)
		.Text_Lambda([Appearance, Look]()
		{
			const auto* Face = Appearance();
			return (Look->IsEditing() ? Look->bFaceView : Face && Face->bPreviewFace)
				? NSLOCTEXT("RPGEquipment", "Body", "전신")
				: NSLOCTEXT("RPGEquipment", "Face", "얼굴");
		})
		.OnClicked_Lambda([Appearance, Look]()
		{
			if (Look->IsEditing()) Look->bFaceView = !Look->bFaceView;
			else if (auto* Face = Appearance()) Face->bPreviewFace = !Face->bPreviewFace;
			return FReply::Handled();
		})
	];
	Choices->AddSlot().AutoWidth().Padding(4.f, 0.f)
	[
		SNew(SButton).Text(NSLOCTEXT("RPGEquipment", "EditLook", "외형 편집"))
		.Visibility_Lambda([Look] { return Look->IsEditing() ? EVisibility::Collapsed : EVisibility::Visible; })
		.OnClicked_Lambda([Appearance, Look]
		{
			if (auto* Face = Appearance()) Look->Begin(Cast<APawn>(Face->GetOwner()));
			return FReply::Handled();
		})
	];
	Choices->AddSlot().AutoWidth().Padding(4.f, 0.f)
	[
		SNew(SButton).Text(NSLOCTEXT("RPGEquipment", "Front", "정면"))
		.Visibility_Lambda([Look] { return Look->IsEditing() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnClicked_Lambda([Look] { Look->Yaw = 0.f; return FReply::Handled(); })
	];
	Choices->AddSlot().AutoWidth()
	[
		SNew(SButton)
		.Visibility_Lambda([Look] { return Look->IsEditing() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Text_Lambda([Look]
		{
			return Look->bShowEquipment ? NSLOCTEXT("RPGEquipment", "HideGear", "장비 숨김")
				: NSLOCTEXT("RPGEquipment", "ShowGear", "장비 보기");
		})
		.OnClicked_Lambda([Look]
		{
			Look->bShowEquipment = !Look->bShowEquipment;
			return FReply::Handled();
		})
	];
	Host->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)
		.Visibility_Lambda([Appearance]()
		{
			const auto* Face = Appearance();
			return Face && Face->HasFaceControls() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		}) [Choices]);
}

void URPGInventoryProjectionWidget::ReleaseEquipmentPortrait()
{
	if (EquipmentLook) EquipmentLook->Cancel();
	if (EquipmentPortraitImage)
	{
		EquipmentPortraitImage->SetBrush(FSlateBrush());
		EquipmentPortraitImage->SetVisibility(ESlateVisibility::Collapsed);
		if (UWidget* Silhouette = WidgetTree->FindWidget(TEXT("EquipmentSilhouette")))
			Silhouette->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UWidget* Placeholder = WidgetTree->FindWidget(TEXT("PreviewText")))
			Placeholder->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	EquipmentPortrait.Reset();
	TimeUntilPortraitUpdate = 0.f;
}

void URPGInventoryProjectionWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (!EquipmentPortraitImage || !IsActivated() || !IsVisible() || !FApp::CanEverRender()) return;

	TimeUntilPortraitUpdate -= DeltaSeconds;
	if (TimeUntilPortraitUpdate > 0.f) return;
	TimeUntilPortraitUpdate = 1.f / 15.f;

	auto* Character = Cast<ACharacter>(GetOwningPlayerPawn());
	if (EquipmentLook && !EquipmentLook->IsEditing(Character)) EquipmentLook->Cancel();
	const USkeletalMeshComponent* Mesh = IsValid(Character) ? Character->GetMesh() : nullptr;
	if (!IsValid(Mesh) || !Mesh->IsRegistered() || !Mesh->GetSkeletalMeshAsset())
	{
		if (EquipmentPortrait) ReleaseEquipmentPortrait();
		return;
	}

	const FVector2D Size = EquipmentPortraitImage->GetParent()->GetCachedGeometry().GetLocalSize();
	if (Size.X <= 0.f || Size.Y <= 0.f) return;

	if (!EquipmentPortrait) EquipmentPortrait = MakeShared<FRPGEquipmentPortrait>();
	if (auto* Texture = EquipmentPortrait->Draw(*Character, Size.X / Size.Y, EquipmentLook.Get()))
	{
		if (EquipmentPortraitImage->GetBrush().GetResourceObject() != Texture)
		{
			EquipmentPortraitImage->SetBrushResourceObject(Texture);
			EquipmentPortraitImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UWidget* Silhouette = WidgetTree->FindWidget(TEXT("EquipmentSilhouette")))
				Silhouette->SetVisibility(ESlateVisibility::Hidden);
			if (UWidget* Placeholder = WidgetTree->FindWidget(TEXT("PreviewText")))
				Placeholder->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	else
	{
		ReleaseEquipmentPortrait();
	}
}

FKey URPGInventoryProjectionWidget::GetWindowDragMouseButton() const
{
	return EKeys::LeftMouseButton;
}

void URPGInventoryProjectionWidget::RequestCloseWindow()
{
	SetVisibility(ESlateVisibility::Collapsed);
	if (IsActivated()) DeactivateWidget();
	else OnWindowClosed.Broadcast();
}

TOptional<FSlateRect> URPGInventoryProjectionWidget::GetWindowDragScreenBounds() const
{
	if (!GetOwningPlayer())
	{
		return {};
	}
	// Use this player's screen rather than the entire desktop/editor window.
	const FGeometry ScreenGeometry =
		UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(GetOwningPlayer());
	const FSlateRect Bounds = ScreenGeometry.GetRenderBoundingRect();
	return Bounds.IsValid() && !Bounds.IsEmpty()
		? TOptional<FSlateRect>(Bounds) : TOptional<FSlateRect>();
}

void URPGInventoryProjectionWidget::NativeDestruct()
{
	ReleaseEquipmentPortrait();
	if (CloseWindowButton) CloseWindowButton->OnClicked.RemoveDynamic(this, &ThisClass::RequestCloseWindow);
	CancelSplitQuantitySelection();
	if (SplitQuantityPanel) SplitQuantityPanel->RemoveFromParent();
	if (SplitQuantityInput)
	{
		SplitQuantityInput->OnTextChanged.RemoveDynamic(this, &ThisClass::HandleSplitQuantityChanged);
		SplitQuantityInput->OnTextCommitted.RemoveDynamic(this, &ThisClass::HandleSplitQuantityCommitted);
	}
	if (ConfirmSplitQuantityButton) ConfirmSplitQuantityButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleConfirmSplitQuantity);
	if (CancelSplitQuantityButton) CancelSplitQuantityButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleCancelSplitQuantity);
	SplitQuantityPanel = nullptr; SplitQuantityDescription = nullptr; SplitQuantityInput = nullptr;
	ConfirmSplitQuantityButton = nullptr; CancelSplitQuantityButton = nullptr;
	OnWindowClosed.Broadcast();
	if (MailTabButton)
	{
		MailTabButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleMailTabClicked);
		MailTabButton->RemoveFromParent();
		MailTabButton = nullptr;
	}
	if (RetryLoadButton)
	{
		RetryLoadButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleRetryLoadClicked);
		RetryLoadButton->RemoveFromParent();
		RetryLoadButton = nullptr;
	}
	if (InventoryRecoveryButton)
	{
		InventoryRecoveryButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleInventoryRecoveryClicked);
		InventoryRecoveryButton->RemoveFromParent();
		InventoryRecoveryButton = nullptr;
	}
	if (InventoryTabButton)
	{
		InventoryTabButton->OnClicked.RemoveDynamic(
			this, &ThisClass::HandleInventoryTabClicked);
	}
	if (EquipmentTabButton)
	{
		EquipmentTabButton->OnClicked.RemoveDynamic(
			this, &ThisClass::HandleEquipmentTabClicked);
	}
	UnbindViewModel();
	if (bOwnsInventoryViewModel && InventoryViewModel)
	{
		InventoryViewModel->InitializeFromPlayerController(nullptr);
	}
	InventoryViewModel = nullptr;
	bOwnsInventoryViewModel = false;

	Super::NativeDestruct();
}

void URPGInventoryProjectionWidget::NativeOnDeactivated()
{
	ReleaseEquipmentPortrait();
	CancelSplitQuantitySelection();
	Super::NativeOnDeactivated();
	OnWindowClosed.Broadcast();
}

FReply URPGInventoryProjectionWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (bSplitQuantityOpen && (Event.GetKey() == EKeys::Escape || RPGConfirmationInput::IsBack(Event)))
	{
		HandleCancelSplitQuantity();
		return FReply::Handled();
	}
	if (ARPGPlayerController* Controller = Cast<ARPGPlayerController>(GetOwningPlayer()))
	{
		if (Controller->HandlePlayerWindowKeyDown(this, Event)) return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void URPGInventoryProjectionWidget::RefreshFromViewModel()
{
	if (!InventoryViewModel)
	{
		return;
	}
	RefreshSplitQuantitySelection();
	RefreshStatusFromViewModel();
	if (InventoryItemsText)
		InventoryItemsText->SetText(BuildProjectionText(InventoryViewModel->InventoryItems.FilterByPredicate(
			[this](const auto& Entry) { return RPGItemInventoryPolicy::Contains(ActiveCategory, Entry.GetSlotIndex()); }), false));
	if (EquipmentItemsText)
		EquipmentItemsText->SetText(BuildProjectionText(InventoryViewModel->EquipmentItems, true));
	if (InventoryGrid)
		FillInventoryGrid(WidgetTree, InventoryGrid, InventoryViewModel->InventoryItems, InventoryViewModel, ActiveCategory);
	if (EquipmentLeftSlots && EquipmentRightSlots)
		FillEquipmentSlots(WidgetTree, EquipmentLeftSlots, EquipmentRightSlots, InventoryViewModel->EquipmentItems, InventoryViewModel);
}

void URPGInventoryProjectionWidget::RefreshStatusFromViewModel()
{
	if (!InventoryViewModel) return;
	if (SortBagButton) SortBagButton->SetIsEnabled(InventoryViewModel->CanSortInventoryTab(ActiveCategory));
	// Keep the active tab legible and focusable. Reselecting it is a no-op.
	auto MarkTab = [this](UButton* Button, EItemCategory Category)
	{
		if (!Button) return;
		const bool bSelected = ActiveCategory == Category;
		if (auto* Text = Cast<UTextBlock>(Button->GetContent()))
			Text->SetColorAndOpacity(bSelected ? FSlateColor(FLinearColor(1.f, .82f, .47f)) : FSlateColor::UseForeground());
		if (const auto* Template = Cast<UButton>(WidgetTree->FindWidget(TEXT("InventoryActionButtonStyle"))))
		{
			auto Style = Template->GetStyle();
			if (bSelected) Style.SetNormal(Style.Hovered);
			Button->SetStyle(Style);
		}
	};
	MarkTab(BagEquipmentButton, EItemCategory::Equip);
	MarkTab(BagConsumablesButton, EItemCategory::Consume);
	MarkTab(BagOtherButton, EItemCategory::Craft);
	RefreshInventoryCapacity();
	// The command feedback row already describes recovery and storage failures.
	// Keep load and reward messages separate so an acknowledgement cannot erase them.
	TArray<FText> Notices;
	const bool bRevoked = InventoryViewModel->bInventoryAuthorityRevoked;
	if (InventoryGrid && WidgetTree)
		if (auto* Hint = WidgetTree->FindWidget(TEXT("InventoryInteractionHint")))
			Hint->SetVisibility(bRevoked ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (bRevoked)
	{
		Notices.Add(NSLOCTEXT("RPGItemUI", "InventoryAuthorityRevoked",
			"이 던전에서 아이템 사용이 종료됐습니다. 저장된 변경 사항은 유지됩니다."));
	}
	else
	{
		if (InventoryViewModel->LoadState == ERPGInventoryProjectionLoadState::Loading)
			Notices.Add(NSLOCTEXT("RPGItemUI", "ItemsLoading", "아이템을 불러오고 있습니다."));
		else if (InventoryViewModel->LoadState == ERPGInventoryProjectionLoadState::Failed)
			Notices.Add(NSLOCTEXT("RPGItemUI", "ItemsFailed", "아이템을 불러오지 못했습니다."));
		if (!InventoryViewModel->RewardDeliveryMessage.IsEmpty())
			Notices.Add(InventoryViewModel->RewardDeliveryMessage);
	}
	LoadStateText->SetText(FText::Join(FText::FromString(TEXT("\n")), Notices));
	LoadStateText->SetVisibility(Notices.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (InventoryRecoveryButton)
	{
		InventoryRecoveryButton->SetVisibility(!bRevoked && InventoryViewModel->bHasInventoryRecovery ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		InventoryRecoveryButton->SetIsEnabled(InventoryViewModel->bCanRetryInventoryRecovery);
	}
	if (RetryLoadButton)
	{
		RetryLoadButton->SetVisibility(!bRevoked && InventoryViewModel->LoadState ==
			ERPGInventoryProjectionLoadState::Failed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (CommandResultText)
	{
		const FText Feedback = InventoryViewModel->GetCommandFeedbackText();
		CommandResultText->SetText(Feedback);
		CommandResultText->SetVisibility(Feedback.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void URPGInventoryProjectionWidget::RefreshInteractionFromViewModel()
{
	if (SortBagButton && InventoryViewModel) SortBagButton->SetIsEnabled(InventoryViewModel->CanSortInventoryTab(ActiveCategory));
	if (!InventoryViewModel) return;
	RefreshSplitQuantitySelection();
	RefreshStatusFromViewModel();
	if (WidgetTree) WidgetTree->ForEachWidget([](UWidget* Widget)
	{
		if (auto* Cell = Cast<URPGInventoryProjectionItemSlotWidget>(Widget)) Cell->RefreshInteractionState();
	});
}

void URPGInventoryProjectionWidget::RefreshInventoryCapacity()
{
	if (!InventoryCapacityText || !InventoryViewModel) return;
	const FRPGInventoryCapacityPresentation Capacity = InventoryViewModel->GetInventoryCapacityForCategory(ActiveCategory);
	const FLinearColor Muted(0.65f, 0.72f, 0.79f, 1.f);
	if (!Capacity.bHasSnapshot)
	{
		InventoryCapacityText->SetText(NSLOCTEXT("RPGItemUI", "CapacityUnavailable", "가방 용량 확인 전"));
		InventoryCapacityText->SetColorAndOpacity(FSlateColor(Muted));
		return;
	}
	TArray<FText> Parts;
	Parts.Add(FText::Format(NSLOCTEXT("RPGItemUI", "CapacityCounts", "사용 {0} / {1}칸   ·   빈칸 {2}"),
		FText::AsNumber(Capacity.OccupiedSlots), FText::AsNumber(Capacity.TotalSlots), FText::AsNumber(Capacity.FreeSlots)));
	if (Capacity.ReservedEmptySlots > 0)
		Parts.Add(FText::Format(NSLOCTEXT("RPGItemUI", "CapacityReserved", "예약 {0}칸"),
			FText::AsNumber(Capacity.ReservedEmptySlots)));
	FLinearColor Color(0.75f, 0.83f, 0.71f, 1.f);
	if (Capacity.bItemChangesBlocked)
	{
		Parts.Add(NSLOCTEXT("RPGItemUI", "CapacityChangesBlocked", "변경 불가"));
		Color = Muted;
	}
	else if (Capacity.OccupiedSlots == Capacity.TotalSlots)
	{
		Parts.Add(NSLOCTEXT("RPGItemUI", "CapacityFull", "가방이 가득 찼습니다"));
		Color = FLinearColor(1.f, 0.45f, 0.35f, 1.f);
	}
	else if (Capacity.FreeSlots == 0)
	{
		Parts.Add(NSLOCTEXT("RPGItemUI", "CapacityAllReserved", "남은 칸 모두 예약 중"));
		Color = FLinearColor(1.f, 0.78f, 0.35f, 1.f);
	}
	InventoryCapacityText->SetText(FText::Join(FText::FromString(TEXT("   ·   ")), Parts));
	InventoryCapacityText->SetColorAndOpacity(FSlateColor(Color));
}

FText URPGInventoryProjectionWidget::GetDisplayedStatus() const
{
	return LoadStateText ? LoadStateText->GetText() : FText::GetEmpty();
}

void URPGInventoryProjectionWidget::BindViewModel()
{
	if (!InventoryViewModel || bViewModelBound)
	{
		return;
	}

	const INotifyFieldValueChanged::FFieldValueChangedDelegate Delegate =
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
			this,
			&ThisClass::HandleViewModelFieldChanged);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::
			LoadState,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::
			InventoryItems,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::
			EquipmentItems,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::MailItems,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::RewardDeliveryMessage,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::
			LastCommandResult,
		Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::
			bHasLastCommandResult,
		Delegate);
	bViewModelBound = true;
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::bHasInventoryRecovery, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::bCanRetryInventoryRecovery, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::bInventoryRecoveryInFlight, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::bInventoryAuthorityRevoked, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::bInventoryRecoveryStorageBlocked, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::PendingItemCommandCount, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::LocalActionFeedback, Delegate);
	InventoryViewModel->AddFieldValueChangedDelegate(
		URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor::NewItemHighlightRevision, Delegate);
}

void URPGInventoryProjectionWidget::UnbindViewModel()
{
	if (InventoryViewModel && bViewModelBound)
	{
		InventoryViewModel->RemoveAllFieldValueChangedDelegates(this);
	}
	bViewModelBound = false;
}

void URPGInventoryProjectionWidget::HandleViewModelFieldChanged(
	UObject* Object,
	UE::FieldNotification::FFieldId FieldId)
{
	if (Object == InventoryViewModel)
	{
		using FFields = URPGInventoryProjectionViewModel::FFieldNotificationClassDescriptor;
		if (FieldId == FFields::InventoryItems || FieldId == FFields::EquipmentItems || FieldId == FFields::MailItems)
			RefreshFromViewModel();
		else
			RefreshInteractionFromViewModel();
	}
}

void URPGInventoryProjectionWidget::HandleInventoryTabClicked()
{
	if (ARPGPlayerController* Controller =
		Cast<ARPGPlayerController>(GetOwningPlayer()))
	{
		Controller->ShowInventoryProjection();
	}
}

void URPGInventoryProjectionWidget::HandleEquipmentTabClicked()
{
	if (ARPGPlayerController* Controller =
		Cast<ARPGPlayerController>(GetOwningPlayer()))
	{
		Controller->ShowEquipmentProjection();
	}
}

void URPGInventoryProjectionWidget::HandleMailTabClicked()
{
	if (ARPGPlayerController* Controller = Cast<ARPGPlayerController>(GetOwningPlayer()))
	{
		Controller->ShowRewardMail();
	}
}

void URPGInventoryProjectionWidget::HandleRetryLoadClicked()
{
	if (InventoryViewModel) InventoryViewModel->RequestRetryLoad();
}

void URPGInventoryProjectionWidget::HandleInventoryRecoveryClicked()
{
	if (InventoryViewModel) InventoryViewModel->RequestRetryInventoryCommand();
}

bool URPGInventoryProjectionWidget::EnsureSplitQuantityControls()
{
	if (SplitQuantityPanel) return true;
	if (!WidgetTree || !InventoryGrid) return false; // not the separate equipment window
	auto* Parent = CommandResultText ? Cast<UVerticalBox>(CommandResultText->GetParent()) : nullptr;
	if (!Parent && LoadStateText) Parent = Cast<UVerticalBox>(LoadStateText->GetParent());
	if (!Parent) return false; // unsupported BP layouts fail closed, without a whole-stack move
	SplitQuantityPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SplitQuantityPanel"));
	Parent->AddChildToVerticalBox(SplitQuantityPanel);
	SplitQuantityPanel->SetVisibility(ESlateVisibility::Collapsed);
	SplitQuantityDescription = WidgetTree->ConstructWidget<UTextBlock>();
	SplitQuantityDescription->SetAutoWrapText(true);
	SplitQuantityPanel->AddChildToVerticalBox(SplitQuantityDescription);
	auto* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
	SplitQuantityPanel->AddChildToVerticalBox(Actions);
	SplitQuantityInput = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("SplitQuantityInput"));
	SplitQuantityInput->SetMinDesiredWidth(120.f);
	SplitQuantityInput->SetSelectAllTextWhenFocused(true);
	SplitQuantityInput->SetClearKeyboardFocusOnCommit(false);
	SplitQuantityInput->SetHintText(NSLOCTEXT("RPGItemUI", "SplitWholeQuantity", "수량 입력"));
	Actions->AddChildToHorizontalBox(SplitQuantityInput);
	const auto AddButton = [this, Actions](const FName Name, const FText& Label)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(Label); Button->SetContent(Text); Actions->AddChildToHorizontalBox(Button);
		return Button;
	};
	ConfirmSplitQuantityButton = AddButton(TEXT("ConfirmSplitQuantityButton"), NSLOCTEXT("RPGItemUI", "ConfirmSplit", "나누기"));
	CancelSplitQuantityButton = AddButton(TEXT("CancelSplitQuantityButton"), NSLOCTEXT("RPGItemUI", "CancelSplit", "취소"));
	SplitQuantityInput->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleSplitQuantityChanged);
	SplitQuantityInput->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandleSplitQuantityCommitted);
	ConfirmSplitQuantityButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirmSplitQuantity);
	CancelSplitQuantityButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCancelSplitQuantity);
	return true;
}

bool URPGInventoryProjectionWidget::OpenSplitQuantitySelection(const FGuid ItemId,
	const int64 ExpectedRevision, const int32 DestinationSlot)
{
	FRPGInventoryProjectionEntry Source;
	if (bSplitQuantityOpen || !InventoryViewModel || !EnsureSplitQuantityControls() ||
		!InventoryViewModel->CanSplitItem(ItemId, ExpectedRevision, DestinationSlot, 1) ||
		!InventoryViewModel->TryGetInventoryDragEntry(ItemId, Source)) return false;
	SplitSourceId = ItemId; SplitExpectedRevision = ExpectedRevision;
	SplitDestinationSlot = DestinationSlot; SplitSourceQuantity = Source.GetQuantity();
	bSplitQuantityOpen = true;
	SplitQuantityDescription->SetText(FText::Format(NSLOCTEXT("RPGItemUI", "SplitQuantityRange",
		"{0} 나누기   ·   {1}번 칸으로 옮길 수량을 입력하세요. (1~{2})\nEnter 확인   ·   Esc 취소"),
		InventoryViewModel->GetItemPresentation(ItemId).DisplayName, FText::AsNumber(DestinationSlot % RPGItemInventoryPolicy::SlotsPerTab + 1),
		FText::AsNumber(SplitSourceQuantity - 1)));
	SplitQuantityInput->SetText(FText::FromString(FString::FromInt(SplitSourceQuantity / 2)));
	SplitQuantityPanel->SetVisibility(ESlateVisibility::Visible);
	RefreshSplitQuantitySelection();
	if (IsInViewport() && GetOwningPlayer()) SplitQuantityInput->SetUserFocus(GetOwningPlayer());
	return bSplitQuantityOpen;
}

bool URPGInventoryProjectionWidget::IsSplitSnapshotValid() const
{
	FRPGInventoryProjectionEntry Source;
	return bSplitQuantityOpen && InventoryViewModel &&
		InventoryViewModel->CanSplitItem(SplitSourceId, SplitExpectedRevision, SplitDestinationSlot, 1) &&
		InventoryViewModel->TryGetInventoryDragEntry(SplitSourceId, Source) && Source.GetQuantity() == SplitSourceQuantity;
}

bool URPGInventoryProjectionWidget::TryReadSplitQuantity(int32& OutQuantity) const
{
	OutQuantity = 0;
	if (!SplitQuantityInput || SplitSourceQuantity < 2) return false;
	const FString Text = SplitQuantityInput->GetText().ToString();
	if (Text.IsEmpty() || Text.Len() > 10) return false;
	int64 Value = 0;
	for (const TCHAR Digit : Text)
	{
		if (Digit < TCHAR('0') || Digit > TCHAR('9')) return false;
		Value = Value * 10 + (Digit - TCHAR('0'));
		if (Value >= SplitSourceQuantity) return false;
	}
	if (Value <= 0) return false;
	OutQuantity = static_cast<int32>(Value);
	return true;
}

bool URPGInventoryProjectionWidget::CanConfirmSplitQuantitySelection() const
{
	int32 Quantity;
	return IsSplitSnapshotValid() && TryReadSplitQuantity(Quantity);
}

bool URPGInventoryProjectionWidget::ConfirmSplitQuantitySelection(FGuid& OutRequestId)
{
	OutRequestId.Invalidate();
	int32 Quantity;
	if (!IsSplitSnapshotValid()) { CancelSplitQuantitySelection(); return false; }
	if (!TryReadSplitQuantity(Quantity)) return false;
	const FGuid ItemId = SplitSourceId;
	const int64 Revision = SplitExpectedRevision;
	const int32 DestinationSlot = SplitDestinationSlot;
	CancelSplitQuantitySelection(); // close first so reentrant delegates/double clicks cannot resubmit
	return InventoryViewModel->RequestSplitItem(ItemId, Revision, DestinationSlot, Quantity, OutRequestId);
}

void URPGInventoryProjectionWidget::CancelSplitQuantitySelection()
{
	bSplitQuantityOpen = false; SplitSourceId.Invalidate(); SplitExpectedRevision = 0;
	SplitDestinationSlot = INDEX_NONE; SplitSourceQuantity = 0;
	if (SplitQuantityPanel) SplitQuantityPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (ConfirmSplitQuantityButton) ConfirmSplitQuantityButton->SetIsEnabled(false);
}

void URPGInventoryProjectionWidget::RefreshSplitQuantitySelection()
{
	if (!bSplitQuantityOpen) return;
	if (!IsSplitSnapshotValid()) { CancelSplitQuantitySelection(); return; }
	if (ConfirmSplitQuantityButton) ConfirmSplitQuantityButton->SetIsEnabled(CanConfirmSplitQuantitySelection());
}

void URPGInventoryProjectionWidget::HandleSplitQuantityChanged(const FText&)
{
	RefreshSplitQuantitySelection();
}

void URPGInventoryProjectionWidget::HandleSplitQuantityCommitted(const FText&, const ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter) HandleConfirmSplitQuantity();
}

void URPGInventoryProjectionWidget::HandleConfirmSplitQuantity()
{
	FGuid RequestId;
	ConfirmSplitQuantitySelection(RequestId);
	if (!bSplitQuantityOpen && IsInViewport() && GetOwningPlayer()) SetUserFocus(GetOwningPlayer());
}

void URPGInventoryProjectionWidget::HandleCancelSplitQuantity()
{
	CancelSplitQuantitySelection();
	if (IsInViewport() && GetOwningPlayer()) SetUserFocus(GetOwningPlayer());
}

void URPGInventoryProjectionWidget::EnsureBagTabControls()
{
	if (!WidgetTree || !InventoryGrid || BagEquipmentButton) return;
	auto* Parent = LoadStateText ? LoadStateText->GetParent() : nullptr;
	if (!Parent || !Parent->CanAddMoreChildren()) return;
	auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BagCategoryControls"));
	Parent->AddChild(Row);
	const auto Add = [this, Row](FName Name, const FText& Label)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(Label); Button->SetContent(Text);
		Row->AddChildToHorizontalBox(Button);
		RPGInventoryArt::ApplyBagButtonArt(WidgetTree, Button);
		auto* TabSlot = CastChecked<UHorizontalBoxSlot>(Button->Slot);
		TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TabSlot->SetPadding(FMargin(0.f, 8.f, 6.f, 8.f));
		return Button;
	};
	BagEquipmentButton = Add(TEXT("BagEquipmentButton"), NSLOCTEXT("RPGItemUI", "BagEquipmentTab", "장비"));
	BagConsumablesButton = Add(TEXT("BagConsumablesButton"), NSLOCTEXT("RPGItemUI", "BagConsumablesTab", "소모품"));
	BagOtherButton = Add(TEXT("BagOtherButton"), NSLOCTEXT("RPGItemUI", "BagOtherTab", "기타"));
	SortBagButton = Add(TEXT("SortBagButton"), NSLOCTEXT("RPGItemUI", "SortBagTab", "정렬"));
	BagEquipmentButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBagEquipment);
	BagConsumablesButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBagConsumables);
	BagOtherButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBagOther);
	SortBagButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSortBag);
}
void URPGInventoryProjectionWidget::SelectInventoryCategory(EItemCategory Category)
{
	if (!RPGItemInventoryPolicy::IsTab(Category) || Category == ActiveCategory) return;
	CancelSplitQuantitySelection();
	ActiveCategory = Category;
	RefreshFromViewModel();
}
void URPGInventoryProjectionWidget::HandleBagEquipment() { SelectInventoryCategory(EItemCategory::Equip); }
void URPGInventoryProjectionWidget::HandleBagConsumables() { SelectInventoryCategory(EItemCategory::Consume); }
void URPGInventoryProjectionWidget::HandleBagOther() { SelectInventoryCategory(EItemCategory::Craft); }
void URPGInventoryProjectionWidget::HandleSortBag()
{
	FGuid Request;
	if (InventoryViewModel) InventoryViewModel->RequestSortInventoryTab(ActiveCategory, Request);
}
