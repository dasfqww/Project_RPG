#pragma once

#include "Blueprint/UserWidget.h"
#include "UI/Debuffs/RPGDebuffPresentation.h"
#include "RPGPlayerDebuffBarWidget.generated.h"

class UAbilitySystemComponent;
class UHorizontalBox;
class UTextBlock;
class USizeBox;
class URPGTargetDebuffComponent;
class URPGDebuffIconWidget;

/** Local player's read-only debuff row. Designed as a child of the Vitals HUD module. */
UCLASS(meta=(DisplayName="Player Debuff Bar"))
class PROJECT_RPG_API URPGPlayerDebuffBarWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	/** Optional explicit preview/host source; switches off automatic owning-Pawn binding. */
	UFUNCTION(BlueprintCallable, Category="UI|Debuffs") void SetDebuffSource(UAbilitySystemComponent* Source);
	/** Use the server-authored compact feed when the observed target has Minimal ASC replication. */
	void SetTargetDebuffSource(URPGTargetDebuffComponent* Value);
	/** For an owner-only party snapshot; no direct peer ASC or component binding. */
	void SetExternalPresentation(const TArray<FRPGHUDDebuff>& Current, bool bResetOrder = false);
	/** Called by the party host before its first TakeWidget; six full-size cells per row. */
	void UsePartyLayout() { bPartyLayout = true; }
	void RefreshPresentation();
	const TArray<FRPGHUDDebuff>& GetDisplayedDebuffs() const { return Displayed; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void BeginDestroy() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	UPROPERTY(EditDefaultsOnly, Category="Debuffs") bool bAutoBindOwningPawn = true;
private:
	struct FEntry { ERPGHUDDebuffKind Kind; int32 StackCount = 0; };
	void ResetDisplayed() { Displayed.Reset(); bResetVisualState = true; }
	void FollowOwner();
	void UnbindController();
	void ApplyPresentation();
	UFUNCTION() void OnOwningPawnChanged(APawn* OldPawn, APawn* NewPawn);
	TWeakObjectPtr<UAbilitySystemComponent> Source;
	TWeakObjectPtr<URPGTargetDebuffComponent> TargetSource;
	TWeakObjectPtr<APlayerController> BoundController;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> DebuffList;
	UPROPERTY(Transient) TObjectPtr<UHorizontalBox> DebuffListOverflow;
	UPROPERTY(Transient) TArray<TObjectPtr<USizeBox>> CellPool;
	TArray<TWeakObjectPtr<UTextBlock>> TimerPool;
	TArray<TWeakObjectPtr<UTextBlock>> StackPool;
	TArray<TWeakObjectPtr<USizeBox>> IconSizePool;
	TArray<TWeakObjectPtr<URPGDebuffIconWidget>> IconPool;
	TArray<FRPGHUDDebuff> Displayed;
	TArray<FEntry> Entries;
	bool bExternalPresentation = false;
	bool bPartyLayout = false;
	bool bResetVisualState = true;
	float RefreshElapsed = 0.f;
};
