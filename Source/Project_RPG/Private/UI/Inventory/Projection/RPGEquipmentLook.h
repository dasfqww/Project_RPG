#pragma once

#include "Character/RPGPlayerPalette.h"

class APawn;
class SWidget;
class UUserWidget;
class USkinnedMeshComponent;

/** A window-local draft. Closing the window or changing pawns drops it. */
struct FRPGEquipmentLook
{
	FRPGPlayerColors Colors;
	uint8 Face = 1;
	bool bFaceView = true;
	bool bShowEquipment = false;
	float Yaw = 0.f;

	void Begin(APawn* Pawn);
	void Cancel() { Target.Reset(); }
	bool IsEditing() const { return Target.IsValid(); }
	bool IsEditing(const APawn* Pawn) const { return Pawn && Target.Get() == Pawn; }
	void Commit(APawn* Pawn);
	void Preview(USkinnedMeshComponent& Copy) const;

	static TSharedRef<SWidget> MakeEditor(UUserWidget& Window, TSharedRef<FRPGEquipmentLook> Look);

private:
	TWeakObjectPtr<APawn> Target;
};
