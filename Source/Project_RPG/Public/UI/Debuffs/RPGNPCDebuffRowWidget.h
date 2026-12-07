#pragma once

#include "Blueprint/UserWidget.h"
#include "RPGNPCDebuffRowWidget.generated.h"

class URPGTargetDebuffComponent;
class URPGPlayerDebuffBarWidget;
class UWidgetComponent;

/** Compact read-only world/screen-space NPC status row. The authored HP widget is not modified. */
UCLASS()
class PROJECT_RPG_API URPGNPCDebuffRowWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static UWidgetComponent* AttachBelowHealth(UWidgetComponent& Health, URPGTargetDebuffComponent& Source);
	/** Both components share the HP world anchor. Express the row's position as a pivot. */
	static FVector2D BelowHealthPivot(FVector2D HealthDrawSize, FVector2D HealthPivot, FVector2D HealthContentSize, FVector2D RowSize);
	void SetSource(URPGTargetDebuffComponent* Value);
	URPGPlayerDebuffBarWidget* GetRow() const { return Row; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
private:
	TWeakObjectPtr<URPGTargetDebuffComponent> Source;
	UPROPERTY(Transient) TObjectPtr<URPGPlayerDebuffBarWidget> Row;
};
