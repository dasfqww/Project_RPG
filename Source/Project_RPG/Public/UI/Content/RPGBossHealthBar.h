#pragma once

#include "Blueprint/UserWidget.h"
#include "RPGBossHealthBar.generated.h"

class ARPGBossCharacter;
struct FOnAttributeChangeData;
struct FRPGBossState;

/** The partial bar is included in Remaining. At an exact threshold the visible bar is full. */
struct FRPGBossHealthBars
{
	int32 Remaining = 0;
	float Fill = 0.f;
	float Total = 0.f;

	static FRPGBossHealthBars Calculate(float Health, float Maximum, int32 Count);
};

/** Shared presentation for the local boss ability and the remote battle HUD. */
UCLASS()
class PROJECT_RPG_API URPGBossHealthBar final : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetBoss(ARPGBossCharacter* InBoss);
	const FRPGBossHealthBars& GetBars() const { return Bars; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	void OnHealthChanged(const FOnAttributeChangeData& Change);
	UFUNCTION()
	void OnEncounterChanged(const FRPGBossState& Previous, const FRPGBossState& Current);
	void Refresh();
	void ClearBars();
	TWeakObjectPtr<ARPGBossCharacter> Boss;
	FRPGBossHealthBars Bars;
	float LastHealth = -1.f;
	float LastMaximum = 0.f;
	int32 Encounter = INDEX_NONE;
	int32 Revision = INDEX_NONE;
	int32 ClockSeconds = INDEX_NONE;
	float NextPhase = 0.f;
	FText Title;
	FText HealthText;
	FString CountText;
	FString LossText;
	float TrailStart = 0.f;
	float HitAge = 1.f;
	float LossAge = 1.f;
};
