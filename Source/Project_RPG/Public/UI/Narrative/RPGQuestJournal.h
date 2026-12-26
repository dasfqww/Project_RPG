#pragma once
#include "Blueprint/UserWidget.h"
#include "RPGQuestJournal.generated.h"

class FRPGNarrativeQuestTracking;
struct FRPGQuestRoute;

UCLASS()
class PROJECT_RPG_API URPGQuestJournal final : public UUserWidget
{
    GENERATED_BODY()
public:
    static bool Toggle(APlayerController* PC, bool bLobby = false);
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual void NativeTick(const FGeometry& Geometry, float Seconds) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
private:
    void Close();
    void Refresh();
    TSharedPtr<FRPGNarrativeQuestTracking> Model;
    TSharedPtr<FRPGQuestRoute> Route;
    TSharedPtr<class SScrollBox> List, Detail;
    TSharedPtr<class STextBlock> Footer;
    TSharedPtr<SWidget> Retry;
    FGuid Character;
    FString Selection, Rendered;
    float Elapsed = 0.f;
    bool bMap = false;
};
