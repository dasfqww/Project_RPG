#include "Manager/UIManager.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Manager/RPGManagerContext.h"
#include "UI/RPGWidgetBase.h"
#include "UI/RPGWindowInputState.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

UUIManager* UUIManager::Get()
{
    return Get(nullptr);
}

UUIManager* UUIManager::Get(const UObject* Context)
{
    check(IsInGameThread());
    if (UUIManager* Manager = Find(Context)) { return Manager; }
    return GetMutableDefault<UUIManager>();
}

UUIManager* UUIManager::Find(const UObject* Context)
{
    if (!IsInGameThread() || (Context && (!IsValid(Context)
        || Context->HasAnyFlags(RF_ClassDefaultObject)))) { return nullptr; }
    ULocalPlayer* Player = nullptr;
    if (const UUserWidget* Widget = Cast<UUserWidget>(Context))
    {
        Player = Widget->GetOwningLocalPlayer();
    }
    else if (const APlayerController* Controller = Cast<APlayerController>(Context))
    {
        Player = Controller->GetLocalPlayer();
    }
    else if (const ULocalPlayer* LocalPlayer = Cast<ULocalPlayer>(Context))
    {
        Player = const_cast<ULocalPlayer*>(LocalPlayer);
    }
    else if (UGameInstance* Instance = RPGManagerContext::ResolveGameInstance(Context))
    {
        Player = Instance->GetFirstGamePlayer();
    }
    UUIManager* Manager = IsValid(Player) ? Player->GetSubsystem<UUIManager>() : nullptr;
    return IsValid(Manager) && !Manager->bDeinitializing ? Manager : nullptr;
}

void UUIManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Panels = MakeShared<FRPGWindowInputState>();
    bDeinitializing = false;
    FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::OnWorldCleanup);
    if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
    {
        Viewport->OnWidgetRemoved.AddUObject(this, &ThisClass::OnViewportWidgetRemoved);
    }
}

void UUIManager::Deinitialize()
{
    bDeinitializing = true;
    FWorldDelegates::OnWorldCleanup.RemoveAll(this);
    if (UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get())
    {
        Viewport->OnWidgetRemoved.RemoveAll(this);
    }
    ClearUI();
    Panels.Reset();
    Super::Deinitialize();
}

void UUIManager::PlayerControllerChanged(APlayerController* NewPlayerController)
{
    if (!NewPlayerController || !Panels || !Panels->IsOwnedBy(*NewPlayerController)) ClearUI();
    Super::PlayerControllerChanged(NewPlayerController);
}

TSharedPtr<FRPGWindowInputState> UUIManager::GetPanelState() const
{
    return bDeinitializing ? nullptr : Panels;
}

bool UUIManager::OpenPanel(UUserWidget& Panel, const int32 Layer, FSimpleDelegate Close,
    const ERPGPanelInput Input, const bool bPlayerScreen)
{
    APlayerController* Controller = Panel.GetOwningPlayer();
    UWorld* World = Controller ? Controller->GetWorld() : nullptr;
    const auto State = GetPanelState();
    if (!State || bClearingUI || Find(&Panel) != this || !World || World->bIsTearingDown
        || Controller->IsActorBeingDestroyed()) return false;
    if (const auto* RPGPanel = Cast<URPGWidgetBase>(&Panel); RPGPanel && RPGPanel->IsRemovingFromParent()) return false;

    TStrongObjectPtr<UUserWidget> KeepAlive(&Panel);
    if (!State->BeginWindow(*Controller, Panel, Layer, Input == ERPGPanelInput::Modal,
        MoveTemp(Close), Input == ERPGPanelInput::PreserveInputMode)) return false;
    if (bDeinitializing || World->bIsTearingDown || !State->ContainsWindow(Panel))
    {
        State->EndWindow(Panel);
        return false;
    }
    if (!Panel.IsInViewport())
    {
        if (bPlayerScreen) Panel.AddToPlayerScreen(Layer);
        else Panel.AddToViewport(Layer);
    }
    if (!Panel.IsInViewport() || !State->ContainsWindow(Panel) || bDeinitializing || World->bIsTearingDown)
    {
        Panel.RemoveFromParent();
        State->EndWindow(Panel);
        return false;
    }
    State->FocusWindow(Panel);
    return State->ContainsWindow(Panel);
}

bool UUIManager::CloseTopPanel(const UUserWidget* Source)
{
    const auto State = GetPanelState();
    return State && !bClearingUI && (!Source || State->ContainsWindow(*Source)) && State->RequestCloseTopWindow();
}

void UUIManager::ClearPanelsForController(const APlayerController& Controller)
{
    if (Panels && Panels->IsOwnedBy(Controller)) ClearUI();
}

void UUIManager::PushUI(URPGWidgetBase* NewUI)
{
    if (UUIManager* Owner = Find(NewUI); Owner && IsValid(NewUI))
    {
        Owner->OpenPanel(*NewUI, 100,
            FSimpleDelegate::CreateUObject(NewUI, &URPGWidgetBase::RemoveFromParent),
            ERPGPanelInput::Modal, true);
    }
}

void UUIManager::PopUI()
{
    CloseTopPanel();
}

void UUIManager::RemoveUI(URPGWidgetBase* TargetUI)
{
    if (UUIManager* Owner = Find(TargetUI); Owner && Owner->Panels && IsValid(TargetUI)
        && Owner->Panels->ContainsWindow(*TargetUI))
    {
        TargetUI->RemoveFromParent();
    }
}

void UUIManager::ForgetUI(URPGWidgetBase* TargetUI)
{
    if (Panels && IsValid(TargetUI)) Panels->EndWindow(*TargetUI);
}

UUserWidget* UUIManager::GetTopUI() const
{
    return Panels ? Panels->GetTopWindow() : nullptr;
}

bool UUIManager::HasUIOpen() const
{
    return Panels && Panels->HasOpenWindows();
}

void UUIManager::ClearUI()
{
    ClearUIForWorld(nullptr);
}

void UUIManager::ClearUIForWorld(UWorld* World)
{
    const auto State = Panels;
    if (!State || bClearingUI) return;
    TGuardValue<bool> ClearingGuard(bClearingUI, true);
    TArray<TStrongObjectPtr<UUserWidget>> Removed;
    for (UUserWidget* Panel : State->GetWindows(World)) Removed.Emplace(Panel);
    if (!World || Removed.Num() == State->GetWindows().Num())
    {
        State->Reset();
    }
    for (const auto& Panel : Removed)
    {
        if (Panel->IsInViewport()) Panel->RemoveFromParent();
        State->EndWindow(*Panel.Get());
    }
}

void UUIManager::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
    ClearUIForWorld(World);
}

void UUIManager::OnViewportWidgetRemoved(UWidget* Widget)
{
    const auto State = Panels;
    if (auto* Panel = Cast<UUserWidget>(Widget); State && Panel) State->EndWindow(*Panel);
}
