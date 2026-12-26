#include "Narrative/RPGNarrativeQuestTracking.h"

bool FRPGNarrativeQuestTracking::Context(FRPGNarrativeTrackingContext& Out) const
{
    FRPGNarrativeTrackingContext Current;
    if (!Provider || !Provider(Current) || !Current.Character.IsValid() || Current.Endpoint.IsEmpty() || Current.Account.IsEmpty()) return false;
    Out = MoveTemp(Current); return true;
}
bool FRPGNarrativeQuestTracking::Matches(const FRPGNarrativeTrackingContext& Current) const
{
    return Character == Current.Character && Endpoint.Equals(Current.Endpoint, ESearchCase::CaseSensitive)
        && Account.Equals(Current.Account, ESearchCase::CaseSensitive);
}
bool FRPGNarrativeQuestTracking::Track(const FGuid OwnerCharacter, const FString& Id)
{
    FRPGNarrativeTrackingContext Current;
    if (!Context(Current) || Current.Character != OwnerCharacter || !Current.bReadable) return false;
    const auto* Quest = Current.Quests.FindByPredicate([&](const auto& Q) { return Q.QuestId.Equals(Id, ESearchCase::CaseSensitive); });
    if (!Quest || Quest->Status == ERPGQuestStatus::Completed) return false;
    bMuted = false;
    Character = Current.Character; Endpoint = MoveTemp(Current.Endpoint); Account = MoveTemp(Current.Account); QuestId = Id;
    return true;
}
bool FRPGNarrativeQuestTracking::Clear(const FGuid OwnerCharacter)
{
    FRPGNarrativeTrackingContext Current;
    if (!Context(Current) || Current.Character != OwnerCharacter || !Matches(Current)) return false;
    QuestId.Reset(); bMuted = true; return true;
}
bool FRPGNarrativeQuestTracking::Read(FRPGQuestProgress& Out)
{
    FRPGNarrativeTrackingContext Current;
    if (QuestId.IsEmpty() || !Context(Current) || !Matches(Current) || !Current.bReadable) return false;
    const auto* Quest = Current.Quests.FindByPredicate([&](const auto& Q) { return Q.QuestId.Equals(QuestId, ESearchCase::CaseSensitive); });
    // Only an authoritative readable snapshot can retire a pin, never a query/auth failure.
    if (!Quest || Quest->Status == ERPGQuestStatus::Completed) { Reset(); return false; }
    Out = *Quest; return true;
}
void FRPGNarrativeQuestTracking::Reset() { bMuted = false; Message.Reset(); Character.Invalidate(); Endpoint.Reset(); Account.Reset(); QuestId.Reset(); }

bool FRPGNarrativeQuestTracking::IsMuted() const
{
    FRPGNarrativeTrackingContext Current;
    return bMuted && Context(Current) && Matches(Current);
}

void FRPGNarrativeQuestTracking::Suggest(bool bMainOffer)
{
    FRPGNarrativeTrackingContext Current;
    if (!Context(Current) || !Current.bReadable) return;
    if (!Matches(Current))
    {
        Reset();
        Endpoint = Current.Endpoint; Account = Current.Account; Character = Current.Character;
    }
    FRPGQuestProgress Pinned;
    if (bMuted || Read(Pinned)) return;
    // Read retires a completed pin. Retain its owner for the completion toast.
    Endpoint = Current.Endpoint; Account = Current.Account; Character = Current.Character;
    for (const auto Category : { ERPGQuestCategory::Main, ERPGQuestCategory::Side })
        for (const auto& Quest : Current.Quests)
            if (Quest.Category == Category && Quest.Status != ERPGQuestStatus::Completed
                && !(Category == ERPGQuestCategory::Side && bMainOffer))
            {
                Track(Current.Character, Quest.QuestId);
                return;
            }
}

void FRPGNarrativeQuestTracking::Notify(const FString& Text, float Seconds)
{
    FRPGNarrativeTrackingContext Current;
    if (!Context(Current) || !Matches(Current) || Text.IsEmpty()) return;
    Message = Text;
    Until = FPlatformTime::Seconds() + Seconds;
}

FString FRPGNarrativeQuestTracking::Notice() const
{
    FRPGNarrativeTrackingContext Current;
    if (!Context(Current) || !Current.bReadable || !Matches(Current)) return {};
    if (Current.bSaving) return TEXT("의뢰 저장 확인 중…");
    if (Current.bNeedsConfirmation) return TEXT("저장 확인 필요  ·  의뢰 수첩에서 저장 결과를 다시 확인하세요");
    return FPlatformTime::Seconds() < Until ? Message : FString();
}

void FRPGNarrativeQuestTracking::Reward(const FString& Session, int32 Inventory, int32 Mail)
{
    FRPGNarrativeTrackingContext Current;
    if (Session.IsEmpty() || Inventory < 0 || Mail < 0 || (!Inventory && !Mail)
        || !Context(Current) || !Matches(Current)) return;
    const FString Key = Character.ToString() + Session;
    if (Delivered.Contains(Key)) return;
    Delivered.Add(Key);
    Notify(FString::Printf(TEXT("던전 보상 획득   ·   가방 %d개   우편 %d개"), Inventory, Mail));
}
