#pragma once

#include "Narrative/RPGNarrativeTypes.h"

// Optional presentation data. Availability and completion always come from the personal snapshot.
namespace RPGQuestGuide
{
    struct FStep
    {
        FString Id, Label, Target, Requires;
        bool bSearch = false;
        FString Level;
        FVector Point = FVector::ZeroVector;
        FString Entry;
        FString Finding;
    };

    struct FGuide
    {
        FString Id, Name, Contact, Region, Description;
        TArray<FStep> Steps;
        FString Reward;
        ERPGQuestCategory Category = ERPGQuestCategory::Main;
    };

    const TArray<FGuide>& Catalog();
    const FGuide* Find(const FString& Id);
    const FStep* Step(const FRPGQuestProgress& Quest, const FString& Objective);
    bool Locked(const FRPGQuestProgress& Quest, const FRPGQuestObjectiveView& Objective);
    const FRPGQuestObjectiveView* Next(const FRPGQuestProgress& Quest);
    FString Label(const FRPGQuestProgress& Quest, const FRPGQuestObjectiveView& Objective);
    FString Summary(const FRPGQuestProgress& Quest);
    FString Kind(ERPGQuestCategory Category);
    FString Change(const FRPGQuestProgress* Previous, const FRPGQuestProgress& Current);
}
