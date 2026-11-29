#include "UI/RPGWindowInputState.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SOverlay.h"

bool FRPGWindowInputState::ContainsWindow(const UUserWidget& Window) const
{
	return Windows.ContainsByPredicate([&Window](const FWindowEntry& Entry) { return Entry.Window.Get() == &Window; });
}

UUserWidget* FRPGWindowInputState::GetTopWindow() const
{
	const FWindowEntry* Top = GetTopEntry();
	return Top ? Top->Window.Get() : nullptr;
}

TArray<UUserWidget*> FRPGWindowInputState::GetWindows(const UWorld* World) const
{
	TArray<UUserWidget*> Result;
	for (const FWindowEntry& Entry : Windows)
	{
		if (UUserWidget* Window = Entry.Window.Get(); Window && (!World || Entry.World.Get() == World))
		{
			Result.Add(Window);
		}
	}
	return Result;
}

UUserWidget* FRPGWindowInputState::FindWindow(TFunctionRef<bool(const UUserWidget&)> Matches) const
{
	for (const FWindowEntry& Entry : Windows)
	{
		if (UUserWidget* Window = Entry.Window.Get(); Window && Matches(*Window))
		{
			return Window;
		}
	}
	return nullptr;
}

const FRPGWindowInputState::FWindowEntry* FRPGWindowInputState::GetTopEntry() const
{
	const FWindowEntry* Top = nullptr;
	for (const FWindowEntry& Entry : Windows)
	{
		if (Entry.Window.IsValid() && (!Top || Entry.Layer >= Top->Layer))
		{
			Top = &Entry;
		}
	}
	return Top;
}

void FRPGWindowInputState::RefreshZOrder()
{
	UGameViewportSubsystem* Viewport = UGameViewportSubsystem::Get();
	if (!Viewport) return;
	TMap<int32, int32> LayerOffsets;
	for (const FWindowEntry& Entry : Windows)
	{
		UUserWidget* Window = Entry.Window.Get();
		if (!Window) continue;
		const int32 ZOrder = Entry.Layer + LayerOffsets.FindOrAdd(Entry.Layer)++;
		auto Slot = Viewport->GetWidgetSlot(Window);
		Slot.ZOrder = ZOrder;
		Viewport->SetWidgetSlot(Window, Slot);

		// UE 5.8 SetWidgetSlot only changes the inner canvas, NOT the viewport's
		// overlay layer. Update that exact host slot in place: removing/re-adding
		// the UUserWidget would destruct controls and interrupt mouse capture.
		const TSharedPtr<SWidget> Content = Window->GetCachedWidget();
		const TSharedPtr<SWidget> Canvas = Content ? Content->GetParentWidget() : nullptr;
		const TSharedPtr<SWidget> Overlay = Canvas ? Canvas->GetParentWidget() : nullptr;
		if (!Canvas || Canvas->GetType() != FName(TEXT("SConstraintCanvas"))
			|| !Overlay || Overlay->GetType() != FName(TEXT("SOverlay"))) continue;
		FChildren* Children = Overlay->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			if (Children->GetChildAt(Index) == Canvas)
			{
				auto& OverlaySlot = const_cast<SOverlay::FOverlaySlot&>(
					static_cast<const SOverlay::FOverlaySlot&>(Children->GetSlotAt(Index)));
				// AddToViewport reserves the first ten layers for built-in controls.
				OverlaySlot.SetZOrder(ZOrder + 10);
				break;
			}
		}
	}
}

bool FRPGWindowInputState::BeginWindow(APlayerController& Controller, UUserWidget& Window,
	const int32 Layer, const bool bUIOnly, FSimpleDelegate Close, const bool bPreserveInputMode)
{
	if (bInputLocksApplied && Owner.Get() != &Controller) return false;
	if (ContainsWindow(Window)) return true;
	const FWindowEntry* Top = GetTopEntry();
	if (Top && Top->bUIOnly && !bUIOnly) return false;
	const bool bFirstWindow = !bInputLocksApplied;
	if (!bInputLocksApplied)
	{
		Owner = &Controller;
		bPreviousCursorVisible = Controller.bShowMouseCursor;
		PreviousFocus.Reset();
		bInputModeChanged = false;
		if (FSlateApplication::IsInitialized() && Controller.GetLocalPlayer())
		{
			const int32 UserIndex = FSlateApplication::Get().GetUserIndexForController(
				Controller.GetLocalPlayer()->GetControllerId());
			PreviousFocus = FSlateApplication::Get().GetUserFocusedWidget(UserIndex);
		}
		// Controller locks are counted. Never reset locks owned by another system.
		Controller.SetIgnoreMoveInput(true);
		Controller.SetIgnoreLookInput(true);
		bInputLocksApplied = true;
	}
	Windows.Add({&Window, Layer, bUIOnly, bPreserveInputMode, MoveTemp(Close), Controller.GetWorld()});
	Controller.SetShowMouseCursor(true);
	RefreshModalInput();
	if (bFirstWindow && ContainsWindow(Window)) OnFirstWindowOpened.Broadcast();
	return ContainsWindow(Window);
}

bool FRPGWindowInputState::UpdateWindowOrder(UUserWidget& Window)
{
	const int32 Index = Windows.IndexOfByPredicate(
		[&Window](const FWindowEntry& Entry) { return Entry.Window.Get() == &Window; });
	if (Index == INDEX_NONE) return false;
	const FWindowEntry* PreviousTop = GetTopEntry();
	// Preserve the previous window order while a UI-only modal owns input.
	if (PreviousTop && PreviousTop->bUIOnly && PreviousTop->Window.Get() != &Window) return false;
	FWindowEntry Entry = MoveTemp(Windows[Index]);
	Windows.RemoveAt(Index);
	Windows.Add(MoveTemp(Entry));
	return true;
}

void FRPGWindowInputState::RaiseWindow(UUserWidget& Window)
{
	// Reapplying the input mode here queues a capture release that can cancel
	// a child button press before it receives mouse-up.
	if (Owner.IsValid() && UpdateWindowOrder(Window)) RefreshZOrder();
}

void FRPGWindowInputState::FocusWindow(UUserWidget& Window)
{
	APlayerController* Controller = Owner.Get();
	if (!Controller || !Controller->GetWorld() || Controller->GetWorld()->bIsTearingDown
		|| !UpdateWindowOrder(Window)) return;
	UUserWidget* Top = GetTopWindow();
	if (!Top) return;
	// TakeWidget may construct a widget and synchronously close it.
	const TSharedRef<SWidget> Focus = Top->TakeWidget();
	if (GetTopWindow() != Top || Owner.Get() != Controller) return;
	const FWindowEntry& Entry = *GetTopEntry();
	RefreshZOrder();
	Controller->SetShowMouseCursor(true);
	if (!Controller->GetLocalPlayer()) return;
	if (!Entry.bPreserveInputMode && Entry.bUIOnly)
	{
		bInputModeChanged = true;
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Focus);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
	}
	else if (!Entry.bPreserveInputMode)
	{
		bInputModeChanged = true;
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Focus);
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
	}
	// Slate can handle a popup's close key before the viewport sees the event.
	// Apply focus now, with UMG's deferred fallback if the widget is not ready yet.
	if (FSlateApplication::IsInitialized() && Top->IsFocusable() && !Top->HasUserFocusedDescendants(Controller))
	{
		Top->SetUserFocus(Controller);
	}
}

void FRPGWindowInputState::EndWindow(UUserWidget& Window)
{
	const bool bWasTop = GetTopWindow() == &Window;
	if (Windows.RemoveAll([&Window](const FWindowEntry& Entry) { return Entry.Window.Get() == &Window; }) == 0) return;
	Windows.RemoveAll([](const FWindowEntry& Entry) { return !Entry.Window.IsValid(); });
	RefreshModalInput();
	UUserWidget* Top = GetTopWindow();
	if (!Top) Reset();
	else if (bWasTop) FocusWindow(*Top);
}

bool FRPGWindowInputState::RequestCloseTopWindow()
{
	const FWindowEntry* Top = GetTopEntry();
	if (!Top || !Top->Close.IsBound()) return false;
	// The callback can remove its own entry or replace the current top.
	const FSimpleDelegate Close = Top->Close;
	Close.ExecuteIfBound();
	return true;
}

void FRPGWindowInputState::RefreshModalInput()
{
	const FWindowEntry* Top = GetTopEntry();
	const UUserWidget* Modal = Top && Top->bUIOnly ? Top->Window.Get() : nullptr;
	TArray<TWeakObjectPtr<UUserWidget>> Restore;
	for (auto It = DisabledByModal.CreateIterator(); It; ++It)
	{
		UUserWidget* Window = It->Get();
		if (Modal && Window && Window != Modal && ContainsWindow(*Window)) continue;
		if (Window) Restore.Add(*It);
		It.RemoveCurrent();
	}
	TArray<TWeakObjectPtr<UUserWidget>> Disable;
	if (Modal)
	{
		for (const FWindowEntry& Entry : Windows)
		{
			if (UUserWidget* Window = Entry.Window.Get(); Window && Window != Modal && Window->GetIsEnabled()
				&& !DisabledByModal.Contains(Entry.Window))
			{
				DisabledByModal.Add(Entry.Window);
				Disable.Add(Entry.Window);
			}
		}
	}
	// Field notifications can close windows. Apply changes outside registry iteration.
	for (const auto& Window : Restore)
	{
		if (Window.IsValid() && !DisabledByModal.Contains(Window)) Window->SetIsEnabled(true);
	}
	for (const auto& Window : Disable)
	{
		if (Window.IsValid() && DisabledByModal.Contains(Window)) Window->SetIsEnabled(false);
	}
}

void FRPGWindowInputState::Reset()
{
	APlayerController* Controller = Owner.Get();
	const bool bRestore = bInputLocksApplied;
	const bool bCursor = bPreviousCursorVisible;
	const bool bRestoreMode = bInputModeChanged;
	const TSharedPtr<SWidget> Focus = PreviousFocus.Pin();
	// Clear our state before focus callbacks can open or close another window.
	Windows.Reset();
	Owner.Reset();
	PreviousFocus.Reset();
	bInputLocksApplied = false;
	bInputModeChanged = false;
	RefreshModalInput();
	if (!Controller || !bRestore) return;
	Controller->SetIgnoreMoveInput(false);
	Controller->SetIgnoreLookInput(false);
	Controller->SetShowMouseCursor(bCursor);
	if (!Controller->GetLocalPlayer()) return;
	if (!bRestoreMode)
	{
		if (Focus && FSlateApplication::IsInitialized())
		{
			const int32 UserIndex = FSlateApplication::Get().GetUserIndexForController(
				Controller->GetLocalPlayer()->GetControllerId());
			FSlateApplication::Get().SetUserFocus(UserIndex, Focus, EFocusCause::SetDirectly);
		}
		return;
	}
	if (bCursor)
	{
		FInputModeGameAndUI Mode;
		if (Focus) Mode.SetWidgetToFocus(Focus);
		Controller->SetInputMode(Mode);
	}
	else Controller->SetInputMode(FInputModeGameOnly());
}
