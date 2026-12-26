#pragma once
#include "CoreMinimal.h"
#include "Narrative/RPGNarrativeTypes.h"

struct PROJECT_RPG_API FRPGNarrativeTrackingContext
{
    FGuid Character;
    FString Endpoint, Account;
    bool bReadable = false;
    TArray<FRPGQuestProgress> Quests;
    bool bSaving = false;
    bool bNeedsConfirmation = false;
};

/** Local display selection only. Provider exposes an already validated personal snapshot. */
class PROJECT_RPG_API FRPGNarrativeQuestTracking
{
public:
    using FProvider = TFunction<bool(FRPGNarrativeTrackingContext&)>;
    explicit FRPGNarrativeQuestTracking(FProvider InProvider) : Provider(MoveTemp(InProvider)) {}
    bool Context(FRPGNarrativeTrackingContext& Out) const;
    bool Track(FGuid Character, const FString& QuestId);
    bool Clear(FGuid Character);
    bool Read(FRPGQuestProgress& Out);
    FString PinnedId() const { return QuestId; }
    void Reset();
    void Suggest(bool bMainOffer = false);
    bool IsMuted() const;
    bool bCompact = false;
    TWeakPtr<struct FRPGQuestRoute> WorldRoute;
    void Notify(const FString& Text, float Seconds = 4.f);
    FString Notice() const;
    void Reward(const FString& Session, int32 Inventory, int32 Mail);
private:
    bool Matches(const FRPGNarrativeTrackingContext& Current) const;
    bool bMuted = false;
    FString Message;
    double Until = 0.;
    TSet<FString> Delivered;
    FProvider Provider;
    FGuid Character;
    FString Endpoint, Account, QuestId;
};
