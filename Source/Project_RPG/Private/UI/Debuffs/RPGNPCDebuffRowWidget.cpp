#include "UI/Debuffs/RPGNPCDebuffRowWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Component/Combat/RPGTargetDebuffComponent.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/Actor.h"
#include "UI/Debuffs/RPGPlayerDebuffBarWidget.h"
#include "UObject/UnrealType.h"

namespace
{
	const FName RowTag(TEXT("RPGNPCDebuffRow"));
	constexpr float Gap = 4.f;

	double AuthoredDimension(const UWidget& Bar, FName PropertyName, double Fallback)
	{
		// TPWBP_StatusBar has authored width/height overrides. Its first Slate desired size
		// can still reflect the uninitialized template or a collapsed animation state.
		const auto* Property = FindFProperty<FNumericProperty>(Bar.GetClass(), PropertyName);
		if (!Property) return Fallback;
		const void* Value = Property->ContainerPtrToValuePtr<void>(&Bar);
		const double Dimension = Property->IsFloatingPoint() ? Property->GetFloatingPointPropertyValue(Value) : double(Property->GetSignedIntPropertyValue(Value));
		return FMath::IsFinite(Dimension) && Dimension > 0. ? Dimension : Fallback;
	}
}

FVector2D URPGNPCDebuffRowWidget::BelowHealthPivot(FVector2D HealthDrawSize, FVector2D HealthPivot, FVector2D HealthContentSize, FVector2D RowSize)
{
	// The authored HP bar is centered in its overlay; the component can be larger than the bar.
	return FVector2D(.5 - (.5 - HealthPivot.X) * HealthDrawSize.X / RowSize.X,
		-((.5 - HealthPivot.Y) * HealthDrawSize.Y + HealthContentSize.Y * .5 + Gap) / RowSize.Y);
}

UWidgetComponent* URPGNPCDebuffRowWidget::AttachBelowHealth(UWidgetComponent& Health, URPGTargetDebuffComponent& Feed)
{
	AActor* Owner = Health.GetOwner();
	if (!IsValid(Owner) || Owner != Feed.GetOwner() || Owner->GetNetMode() == NM_DedicatedServer || !Owner->GetWorld()) return nullptr;
	for (UActorComponent* Component : Owner->GetComponentsByTag(UWidgetComponent::StaticClass(), RowTag))
		if (auto* Existing = Cast<UWidgetComponent>(Component)) return Existing;
	Health.InitWidget();
	UUserWidget* Original = Health.GetUserWidgetObject();
	if (!IsValid(Original)) return nullptr;
	FVector2D HealthSize = Health.GetDrawSize();
	Original->TakeWidget(); Original->ForceLayoutPrepass();
	if (Health.GetDrawAtDesiredSize() || HealthSize.IsZero())
	{
		const FVector2D Desired = Original->GetDesiredSize();
		if (Desired.X > 0. && Desired.Y > 0.) HealthSize = Desired;
	}
	if (HealthSize.X <= 0. || HealthSize.Y <= 0.) return nullptr;
	FVector2D ContentSize = HealthSize;
	if (const UWidget* Bar = Original->GetWidgetFromName(TEXT("WBP_NPC_HealthBar")))
	{
		const FVector2D Desired = Bar->GetDesiredSize();
		if (Desired.X > 0. && Desired.Y > 0.) ContentSize = Desired;
		ContentSize.X = AuthoredDimension(*Bar, TEXT("In Width Override"), ContentSize.X);
		ContentSize.Y = AuthoredDimension(*Bar, TEXT("In Height Override"), ContentSize.Y);
		if (Health.GetDrawAtDesiredSize() || Health.GetDrawSize().IsZero()) HealthSize = ContentSize;
	}
	auto* View = NewObject<URPGNPCDebuffRowWidget>(Owner);
	if (!View || !View->Initialize()) return nullptr;
	View->SetSource(&Feed);
	const FVector2D RowSize(FMath::Clamp(ContentSize.X + 60., 240., 320.), 38.);
	auto* Component = NewObject<UWidgetComponent>(Owner, MakeUniqueObjectName(Owner, UWidgetComponent::StaticClass(), RowTag));
	Component->ComponentTags.Add(RowTag);
	Owner->AddInstanceComponent(Component);
	Component->SetupAttachment(&Health);
	Component->SetWidgetSpace(Health.GetWidgetSpace());
	Component->SetDrawSize(RowSize);
	Component->SetDrawAtDesiredSize(false);
	Component->SetPivot(BelowHealthPivot(HealthSize, Health.GetPivot(), ContentSize, RowSize));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetWindowFocusable(false);
	Component->SetTickWhenOffscreen(false);
	if (Health.GetOwnerPlayer()) Component->SetOwnerPlayer(Health.GetOwnerPlayer());
	Component->RegisterComponent();
	Component->SetWidget(View);
	return Component;
}

void URPGNPCDebuffRowWidget::SetSource(URPGTargetDebuffComponent* Value)
{
	Source = Value;
	if (Row) Row->SetTargetDebuffSource(Value);
}

TSharedRef<SWidget> URPGNPCDebuffRowWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("CompactDebuffScale"));
		Scale->SetStretch(EStretch::ScaleToFit);
		Scale->SetStretchDirection(EStretchDirection::DownOnly);
		WidgetTree->RootWidget = Scale;
		Row = WidgetTree->ConstructWidget<URPGPlayerDebuffBarWidget>(URPGPlayerDebuffBarWidget::StaticClass(), TEXT("NPCDebuffs"));
		Row->SetTargetDebuffSource(Source.Get());
		auto* RowSlot = Cast<UScaleBoxSlot>(Scale->AddChild(Row));
		if (RowSlot) { RowSlot->SetHorizontalAlignment(HAlign_Center); RowSlot->SetVerticalAlignment(VAlign_Top); }
	}
	return Super::RebuildWidget();
}

void URPGNPCDebuffRowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (Row) Row->SetTargetDebuffSource(Source.Get());
}
