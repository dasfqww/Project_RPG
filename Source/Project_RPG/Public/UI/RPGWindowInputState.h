#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UUserWidget;
class UWorld;
class SWidget;

/** Shared local input lifetime, stacking and focus order for player windows. */
class PROJECT_RPG_API FRPGWindowInputState
{
public:
	/** Consumers can release held gameplay inputs without coupling this state to GAS. */
	FSimpleMulticastDelegate OnFirstWindowOpened;
	bool BeginWindow(APlayerController& Controller, UUserWidget& Window, int32 Layer = 20,
		bool bUIOnly = false, FSimpleDelegate Close = {}, bool bPreserveInputMode = false);
	/** Pointer routing supplies focus and capture while this updates the window order. */
	void RaiseWindow(UUserWidget& Window);
	void FocusWindow(UUserWidget& Window);
	void EndWindow(UUserWidget& Window);
	bool RequestCloseTopWindow();
	void Reset();
	bool HasOpenWindows() const { return GetTopWindow() != nullptr; }
	bool IsOwnedBy(const APlayerController& Controller) const { return Owner.Get() == &Controller; }
	TArray<UUserWidget*> GetWindows(const UWorld* World = nullptr) const;
	bool ContainsWindow(const UUserWidget& Window) const;
	UUserWidget* GetTopWindow() const;
	UUserWidget* FindWindow(TFunctionRef<bool(const UUserWidget&)> Matches) const;

private:
	struct FWindowEntry
	{
		TWeakObjectPtr<UUserWidget> Window;
		int32 Layer = 20;
		bool bUIOnly = false;
		bool bPreserveInputMode = false;
		FSimpleDelegate Close;
		TWeakObjectPtr<UWorld> World;
	};
	const FWindowEntry* GetTopEntry() const;
	bool UpdateWindowOrder(UUserWidget& Window);
	void RefreshZOrder();
	void RefreshModalInput();
	TWeakObjectPtr<APlayerController> Owner;
	TArray<FWindowEntry> Windows;
	TWeakPtr<SWidget> PreviousFocus;
	TSet<TWeakObjectPtr<UUserWidget>> DisabledByModal;
	bool bPreviousCursorVisible = false;
	bool bInputLocksApplied = false;
	bool bInputModeChanged = false;
};
