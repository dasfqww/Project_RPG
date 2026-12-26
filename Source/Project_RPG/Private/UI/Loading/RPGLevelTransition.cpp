#include "UI/Loading/RPGLevelTransition.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "LoadingScreenManager.h"
#include "Misc/App.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"

namespace
{
    constexpr double LoadingArtSeconds = 0.15;

    TSharedPtr<FSlateDynamicImageBrush> CaptureView(UGameViewportClient& Viewport)
    {
        const TSharedPtr<SViewport> Widget = Viewport.GetGameViewportWidget();
        TArray<FColor> Pixels;
        FIntVector Size = FIntVector::ZeroValue;
        if (!Widget || !FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size))
        {
            return nullptr;
        }

        // Back buffers need not contain meaningful alpha. Keep this image in memory only.
        for (FColor& Pixel : Pixels)
        {
            Pixel.A = 255;
        }
        static uint32 NextFrame = 0;
        const FName Name(TEXT("RPGTravel"), static_cast<int32>(++NextFrame & MAX_int32));
        return FSlateDynamicImageBrush::CreateWithImageData(Name, FVector2D(Size.X, Size.Y),
            TArray<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
    }
}

bool URPGLevelTransition::ShouldCreateSubsystem(UObject* Outer) const
{
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(), TEXT("NoLoadingScreen"))) return false;
#endif
    return FApp::CanEverRender() && !CastChecked<UGameInstance>(Outer)->IsDedicatedServerInstance();
}

void URPGLevelTransition::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Manager = Collection.InitializeDependency<ULoadingScreenManager>();
    if (Manager.IsValid())
    {
        Manager->OnLoadingScreenVisibilityChangedDelegate().AddUObject(this, &ThisClass::LoadingVisibilityChanged);
    }
}

void URPGLevelTransition::Deinitialize()
{
    if (Manager.IsValid())
    {
        Manager->OnLoadingScreenVisibilityChangedDelegate().RemoveAll(this);
    }
    RemoveReveal();
    DepartingView.Reset();
    LoadingArt = nullptr;
    Super::Deinitialize();
}

UTexture2D* URPGLevelTransition::GetLoadingArt(const UGameInstance* Instance)
{
    // Keep the illustration through the forced GC at the end of each load.
    // Recreating its render resource during the next fade can expose a blank frame.
    auto* Transition = Instance ? Instance->GetSubsystem<URPGLevelTransition>() : nullptr;
    if (Transition && Transition->LoadingArt) return Transition->LoadingArt;

    UTexture2D* Art = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Loading/T_LoadingCitadel.T_LoadingCitadel"));
    if (Transition) Transition->LoadingArt = Art;
    return Art;
}

void URPGLevelTransition::BeginDeparture()
{
    // A pending connection can show the viewport overlay first. A direct map
    // load can set up MoviePlayer first. Both must use the same departing frame.
    if (DepartingView || !GetWorld() || !GetWorld()->HasBegunPlay() || !FSlateApplication::IsInitialized()) return;
    RemoveReveal();
    if (UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient())
    {
        DepartingView = CaptureView(*Viewport);
        FadeStart = FPlatformTime::Seconds();
    }
}

void URPGLevelTransition::LoadingVisibilityChanged(bool bVisible)
{
    if (bVisible)
    {
        BeginDeparture();
        return;
    }

    DepartingView.Reset();
    RemoveReveal();
    UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
    if (!Viewport || !FSlateApplication::IsInitialized()) return;

    // The destination may have a different controller, HUD and camera manager.
    Reveal = SNew(SImage)
        .Visibility(EVisibility::HitTestInvisible)
        .ColorAndOpacity(FLinearColor::Black);
    Viewport->AddViewportWidgetContent(Reveal.ToSharedRef(), MAX_int32);
    RevealTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
        [this, Start = FPlatformTime::Seconds()](float)
        {
            const float Alpha = FMath::SmoothStep(0.0, FadeInSeconds, FPlatformTime::Seconds() - Start);
            Reveal->SetRenderOpacity(1.0f - Alpha);
            if (Alpha < 1.0f) return true;
            RevealTicker.Reset();
            RemoveReveal();
            return false;
        }));
}

void URPGLevelTransition::RemoveReveal()
{
    FTSTicker::GetCoreTicker().RemoveTicker(RevealTicker);
    RevealTicker.Reset();
    if (Reveal)
    {
        if (UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient())
        {
            Viewport->RemoveViewportWidgetContent(Reveal.ToSharedRef());
        }
        Reveal.Reset();
    }
}

double URPGLevelTransition::GetProgressStart(double ShownTime) const
{
    return DepartingView ? FadeStart + FadeOutSeconds + LoadingArtSeconds : ShownTime;
}

TSharedRef<SWidget> URPGLevelTransition::WithDepartureFade(TSharedRef<SWidget> LoadingScreen) const
{
    if (!DepartingView) return LoadingScreen;

    // Only the immutable Slate brush and clock cross to MoviePlayer's loading thread.
    return SNew(SOverlay)
        + SOverlay::Slot()[ LoadingScreen ]
        + SOverlay::Slot()
        [
            SNew(SImage)
            .Image_Lambda([Frame = DepartingView]() -> const FSlateBrush* { return Frame.Get(); })
            .Visibility(EVisibility::HitTestInvisible)
            .ColorAndOpacity_Lambda([Start = FadeStart]()
            {
                const double Elapsed = FPlatformTime::Seconds() - Start;
                const float Brightness = 1.0 - FMath::SmoothStep(0.0, FadeOutSeconds, Elapsed);
                const float Alpha = 1.0 - FMath::SmoothStep(FadeOutSeconds, FadeOutSeconds + LoadingArtSeconds, Elapsed);
                return FSlateColor(FLinearColor(Brightness, Brightness, Brightness, Alpha));
            })
        ];
}
