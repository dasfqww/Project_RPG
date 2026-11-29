#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "UIManager.generated.h"

class URPGWidgetBase;
class UUserWidget;
class UWidget;
class FRPGWindowInputState;

enum class ERPGPanelInput : uint8
{
    GameAndUI,
    Modal,
    PreserveInputMode
};

/** Top-level panels and their input session, owned by one local player. */
UCLASS()
class PROJECT_RPG_API UUIManager : public ULocalPlayerSubsystem
{
    GENERATED_BODY()

public:
    /** Game-thread access. Always returns a receiver; prefer Get(Context) for player ownership. */
    static UUIManager* Get();
    /** Missing owners use a stateless receiver. It never retains widgets. */
    static UUIManager* Get(const UObject* Context);

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

    TSharedPtr<FRPGWindowInputState> GetPanelState() const;
    bool OpenPanel(UUserWidget& Panel, int32 Layer, FSimpleDelegate Close,
        ERPGPanelInput Input = ERPGPanelInput::GameAndUI, bool bPlayerScreen = false);
    bool CloseTopPanel(const UUserWidget* Source = nullptr);
    void ClearPanelsForController(const APlayerController& Controller);

    void PushUI(URPGWidgetBase* NewUI);
    void PopUI();
    void RemoveUI(URPGWidgetBase* TargetUI);
    /** Remove a stack reference after an external RemoveFromParent/feature teardown. */
    void ForgetUI(URPGWidgetBase* TargetUI);
    void ClearUI();
    UUserWidget* GetTopUI() const;
    bool HasUIOpen() const;

private:
    TSharedPtr<FRPGWindowInputState> Panels;
    bool bClearingUI = false;
    bool bDeinitializing = true;

    /** Nullable lookup for routing widget requests without recursing through the fallback. */
    static UUIManager* Find(const UObject* Context);

    void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
    void ClearUIForWorld(UWorld* World);
    void OnViewportWidgetRemoved(UWidget* Widget);
};
