#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RPGExperienceLoadingScreen.generated.h"

/** Shared loading presentation available before any Experience feature is ready. */
UCLASS(Blueprintable)
class PROJECT_RPG_API URPGExperienceLoadingScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    URPGExperienceLoadingScreen(const FObjectInitializer& ObjectInitializer);
    static TSharedRef<SWidget> MakeMapTravelScreen(UGameInstance& Instance);

    // Per-player streaming leaves the world and its viewport running.
    void BeginRegionTransfer();
    bool IsRegionCovered() const;
    void RevealRegion();
    bool IsRegionRevealed() const;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
    bool IsExperienceFailed() const;
    FText GetTitleText() const;
    FText GetMessageText() const;
    double RegionStart = -1.0;
    double RegionArrival = -1.0;
};
