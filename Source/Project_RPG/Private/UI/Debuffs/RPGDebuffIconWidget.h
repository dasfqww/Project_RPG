#pragma once

#include "Components/Widget.h"
#include "UI/Debuffs/RPGDebuffPresentation.h"
#include "RPGDebuffIconWidget.generated.h"

class UTexture2D;

/** Shared, read-only status artwork and temporal emphasis for all HUD hosts. */
UCLASS()
class URPGDebuffIconWidget : public UWidget
{
	GENERATED_BODY()
public:
	URPGDebuffIconWidget(const FObjectInitializer& ObjectInitializer);
	void SetKind(ERPGHUDDebuffKind Value);
	void SetTiming(float Fraction, bool bExpiring, bool bNewlyApplied);
	bool IsExpiring() const { return bNearExpiry; }
	double GetLastArrivalTime() const { return LastArrivalTime; }
	bool HasArtwork() const { return Atlas != nullptr; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
private:
	ERPGHUDDebuffKind Kind = ERPGHUDDebuffKind::Slow;
	float RemainingFraction = 1.f;
	bool bNearExpiry = false;
	double LastArrivalTime = -1.;
	// A hard reference makes the atlas a normal cook dependency, not an editor-only soft path.
	UPROPERTY() TObjectPtr<UTexture2D> Atlas;
	TSharedPtr<class SRPGDebuffIcon> Icon;
};
