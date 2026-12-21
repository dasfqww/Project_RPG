#pragma once

#include "Blueprint/UserWidget.h"
#include "Combat/RPGSupportBuff.h"
#include "RPGSupportBuffBar.generated.h"

/** Non-interactive. The personal strip reads replicated effects, party strips only see the owner snapshot. */
UCLASS()
class URPGSupportBuffBar final : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetParty(const TArray<FRPGSupportBuff>& Effects, double ServerTime);
	void BindPersonal(UAbilitySystemComponent* ASC);
	const TArray<FRPGSupportBuff>& GetDisplayed() const { return Displayed; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
private:
	void Update(const TArray<FRPGSupportBuff>& Effects, double Time);
	void RefreshPersonal();
	UPROPERTY(Transient) TObjectPtr<class USizeBox> Bounds;
	TArray<FRPGSupportBuff> Displayed;
	double Now = 0.;
	TWeakObjectPtr<UAbilitySystemComponent> Source;
	FTimerHandle RefreshTimer;
	bool bParty = false;
};
