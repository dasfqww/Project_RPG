#include "GwangchonCart.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    int64 RoadUtc()
    {
        return (FDateTime::UtcNow() - FDateTime(1970,1,1)).GetTicks() / ETimespan::TicksPerMillisecond;
    }
}

void AGwangchonCart::RequestRoad(const TCHAR* Operation)
{
    if (!HasAuthority() || bTown || Pending.IsValid() || !Version || State.bAwaiting) return;
    Pending = FGuid::NewGuid();
    Action = Operation;
    Order = FString::Printf(TEXT(R"({"Id":"%s","Action":"%s","Round":%d,"Attempt":%d,"Version":%lld,"At":%lld})"),
        *Pending.ToString(EGuidFormats::DigitsWithHyphens), Operation, State.Round, State.Attempt, Version, RoadUtc());
    NextPoll = 0;
    if (Action != TEXT("rope")) State.bAwaiting = true;
    UE_LOG(LogTemp, Display, TEXT("Freight submit %s round=%d version=%lld"), Operation, State.Round, Version);
}

// One outstanding order. The field keeps the same bytes through lost replies,
// and the backend replaces snapshots atomically only after the route commits.
void AGwangchonCart::SyncRoad()
{
    if (Now() < NextPoll || Directory.IsEmpty()) return;
    NextPoll = Now() + .2f;
    const int64 Utc = RoadUtc();
    const FString Request = Directory / TEXT("freight.order");
    if (Pending.IsValid() && !FPaths::FileExists(Request))
    {
        const FString Stage = Request + TEXT(".tmp");
        if (FFileHelper::SaveStringToFile(Order, *Stage, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            IFileManager::Get().Move(*Request, *Stage);
    }
    if (Utc - LastSnapshot > 3500 || (State.Phase != ECartPhase::Normal && Now() >= State.Until))
        State.bAwaiting = true;

    FString Body;
    TSharedPtr<FJsonObject> Data;
    if (!FFileHelper::LoadFileToString(Body, *(Directory / TEXT("freight.state"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Data) || !Data.IsValid()) return;
    const int64 Revision = Data->GetIntegerField(TEXT("Version"));
    const int64 Stamp = Data->GetNumberField(TEXT("Now"));
    if (Revision < Version || Stamp <= LastSnapshot || Utc - Stamp > 3500) return;
    LastSnapshot = Stamp;
    const auto Phase = ECartPhase(Data->GetIntegerField(TEXT("Phase")));
    const int32 Round = Data->GetIntegerField(TEXT("Round"));
    const int32 Attempt = Data->GetIntegerField(TEXT("Attempt"));
    const int64 Until = Data->GetNumberField(TEXT("Until"));
    const bool NewAttempt = State.Round != Round || State.Attempt != Attempt;
    bool Won = false;
    if (Pending.IsValid())
    {
        bool Ack = false;
        for (const auto& Result : Data->GetArrayField(TEXT("Results")))
        {
            FGuid Id;
            auto Receipt = Result->AsObject();
            if (FGuid::Parse(Receipt->GetStringField(TEXT("Id")), Id) && Id == Pending)
            {
                Ack = true;
                Won = Action == TEXT("rescue") && Receipt->GetNumberField(TEXT("Accepted")) > 0;
                break;
            }
        }
        if (Ack || NewAttempt || Phase != State.Phase)
        {
            if (IFileManager::Get().Delete(*Request, false, false, true))
            {
                Pending.Invalidate();
                Action.Reset();
                Order.Reset();
            }
        }
    }
    State.bAwaiting = (Pending.IsValid() && Action != TEXT("rope")) ||
        (Until <= Utc && Phase != ECartPhase::Normal);
    if (Revision == Version) return;

    // Don't replay intermediate spawns after a pause or channel restart.
    const bool JoinedFight = State.Phase == ECartPhase::Danger && !NewAttempt;
    if (NewAttempt && State.Round != Round && State.Round > 0)
        SetPhase(ECartPhase::Normal, Now());
    if (Phase != State.Phase || NewAttempt)
    {
        if (Phase == ECartPhase::Danger) State.Attempt = Attempt - 1;
        SetPhase(Phase, Now());
        State.bRelieved = JoinedFight && !Won && Phase == ECartPhase::Restored;
    }
    Version = Revision;
    State.Round = Round;
    State.Attempt = Attempt;
    State.Started = int64(Data->GetNumberField(TEXT("Start"))) / 1000;
    State.Until = Now() + float(Until - Utc) / 1000.f;
    State.bWickReturned = false;
    State.Journal.Reset();
    for (const auto& Row : Data->GetArrayField(TEXT("Entries")))
    {
        const auto Entry = Row->AsObject();
        FFreightEntry Record;
        Record.Number = Entry->GetIntegerField(TEXT("Round"));
        Record.Started = int64(Entry->GetNumberField(TEXT("Start"))) / 1000;
        Record.Delivered = int64(Entry->GetNumberField(TEXT("End"))) / 1000;
        Record.Answered = int64(Entry->GetNumberField(TEXT("Reply"))) / 1000;
        Record.bRescued = Entry->GetBoolField(TEXT("Rescued"));
        if (Record.Number == Round && Phase == ECartPhase::Restored)
            State.bWickReturned = Record.Answered > 0;
        if (bTown) State.Journal.Add(Record);
    }
    ForceNetUpdate();
    UE_LOG(LogTemp, Display, TEXT("Freight committed round=%d version=%lld phase=%d reply=%d age=%lldms"),
        Round, Version, int(Phase), State.bWickReturned, Utc - Stamp);
}
