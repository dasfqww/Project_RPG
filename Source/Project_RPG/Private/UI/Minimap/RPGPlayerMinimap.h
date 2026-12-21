#pragma once
#include "CoreMinimal.h"
#include "Layout/Geometry.h"
class FSlateWindowElementList;

class APawn;
class UUserWidget;
class UWorld;

namespace RPGPlayerMinimap
{
    void DrawCompassDisc(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
        FVector2D Center, double Radius, FLinearColor Tint);
	bool SupportsWorld(const UWorld* World);
	void Attach(UUserWidget& PlayerHUD, APawn& Pawn);
	bool ToggleFieldOverview(UUserWidget& PlayerHUD, const APawn& Pawn);
	bool ResizeFieldOverview(UUserWidget& PlayerHUD, const APawn& Pawn, float WheelDelta);
}
