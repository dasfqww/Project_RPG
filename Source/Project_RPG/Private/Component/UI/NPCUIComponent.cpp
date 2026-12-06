// Fill out your copyright notice in the Description page of Project Settings.


#include "Component/UI/NPCUIComponent.h"
#include "Character/RPGBossCharacter.h"
#include "UI/RPGWidgetBase.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"

void UNPCUIComponent::RegisterNPCDrawnWidget(URPGWidgetBase* InWidgetToRegister)
{
	if (!IsValid(InWidgetToRegister)) return;
	EnemyDrawnWidgets.AddUnique(InWidgetToRegister);
	// The authored WBP_DefaultBossHealthBar is registered by the existing local boss HP ability.
	// Preserve its name/HP children; extend only the recognized top-aligned health-bar overlay.
	const auto* Boss = Cast<ARPGBossCharacter>(GetOwner());
	if (!Boss || !Boss->TargetDebuffComponent || GetNetMode() == NM_DedicatedServer || !InWidgetToRegister->WidgetTree) return;
	if (auto* Existing = Cast<URPGPlayerDebuffBarWidget>(InWidgetToRegister->GetWidgetFromName(TEXT("BossDebuffs"))))
	{
		Existing->SetTargetDebuffSource(Boss->TargetDebuffComponent);
		return;
	}
	UWidget* Health = InWidgetToRegister->GetWidgetFromName(TEXT("WBP_BossHpBar"));
	UOverlay* Root = Health ? Cast<UOverlay>(Health->GetParent()) : nullptr;
	const auto* HealthSlot = Health ? Cast<UOverlaySlot>(Health->Slot) : nullptr;
	if (!Root || !HealthSlot || HealthSlot->GetVerticalAlignment() != VAlign_Top) return;
	auto* Row = InWidgetToRegister->WidgetTree->ConstructWidget<URPGPlayerDebuffBarWidget>(URPGPlayerDebuffBarWidget::StaticClass(), TEXT("BossDebuffs"));
	Row->SetTargetDebuffSource(Boss->TargetDebuffComponent);
	auto* RowSlot = Root->AddChildToOverlay(Row);
	RowSlot->SetHorizontalAlignment(HAlign_Center);
	RowSlot->SetVerticalAlignment(VAlign_Top);
	// Authored HP bar begins at 80 and is 40 units high; keep a 6-unit separation.
	RowSlot->SetPadding(FMargin(0.f, HealthSlot->GetPadding().Top + 46.f, 0.f, 0.f));
}

void UNPCUIComponent::RemoveNPCDrawnWidgetsIfAny()
{
	if (EnemyDrawnWidgets.IsEmpty())
	{
		return;
	}

	for (URPGWidgetBase* DrawnWidget : EnemyDrawnWidgets)
	{
		if (DrawnWidget)
		{
			DrawnWidget->RemoveFromParent();
		}
	}

	EnemyDrawnWidgets.Empty();
}
