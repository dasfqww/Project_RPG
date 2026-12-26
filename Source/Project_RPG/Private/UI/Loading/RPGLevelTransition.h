#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RPGLevelTransition.generated.h"

struct FSlateDynamicImageBrush;
class SWidget;
class ULoadingScreenManager;
class UTexture2D;

/** Shares the departing view between the viewport and the blocking MoviePlayer. */
UCLASS()
class URPGLevelTransition final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static constexpr double FadeOutSeconds = 0.28;
    static constexpr double FadeInSeconds = 0.35;

    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    void BeginDeparture();
    static UTexture2D* GetLoadingArt(const UGameInstance* Instance);
    TSharedRef<SWidget> WithDepartureFade(TSharedRef<SWidget> LoadingScreen) const;
    double GetProgressStart(double ShownTime) const;

private:
    void LoadingVisibilityChanged(bool bVisible);
    void RemoveReveal();

    TWeakObjectPtr<ULoadingScreenManager> Manager;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> LoadingArt;
    TSharedPtr<FSlateDynamicImageBrush> DepartingView;
    double FadeStart = 0.0;
    TSharedPtr<SWidget> Reveal;
    FTSTicker::FDelegateHandle RevealTicker;
};
