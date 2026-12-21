#pragma once
#include "Narrative/RPGNarrativeQuestTracking.h"

struct FRPGQuestPin
{
    FVector Position;
    FString Icon, Name;
    bool bSearch = false;
    bool bPrimary = false;
};

// A local projection of one snapshot. Actor discovery is shared by the card, compass and maps.
struct FRPGQuestRoute
{
    TArray<FRPGQuestPin> Pins;
    FString Direction, Prompt, Offer;
    bool bOccluded = false;
    void Update(APlayerController& PC, const FRPGQuestProgress* Quest, const FRPGNarrativeTrackingContext& View, bool bOffer);
    const FRPGQuestPin* Primary() const { return Pins.FindByPredicate([](const auto& Pin){ return Pin.bPrimary; }); }
    void PaintPin(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, FVector2D Point,
        const FRPGQuestPin& Pin, double SearchRadius) const;
    void PaintMap(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, FVector2D Center,
        double Radius, const APawn& Pawn, bool bOverview, bool bTerrain) const;
    void PaintWorld(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, APlayerController& PC) const;
private:
    TWeakObjectPtr<UWorld> World;
    TArray<TWeakObjectPtr<AActor>> Actors;
    double ScanAt = 0.;
};
