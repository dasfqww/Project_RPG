#include "GwangchonCart.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Town/RPGTownCharacterComponent.h"

namespace
{
    constexpr float Window = 60;
    constexpr float RestoredSeconds = 900;
}

int32 AGwangchonCart::HelperId(const AGwangchonTask& T) const
{
    auto* PC = Cast<APlayerController>(T.GetOwner());
    if (T.Slot != 0 || !IsValid(PC) || !PC->GetNetConnection() ||
        !PC->FindComponentByClass<URPGTownCharacterComponent>()) return INDEX_NONE;
    auto* PS = PC->GetPlayerState<APlayerState>();
    return IsValid(PS) && State.Helpers.Contains(PS->GetPlayerId()) ? PS->GetPlayerId() : INDEX_NONE;
}

AGwangchonTask* AGwangchonCart::FindHelper(int32 Id) const
{
    if (Id != INDEX_NONE)
        for (auto& T : Tasks)
            if (T.IsValid() && T->Invite.Token.IsValid() && HelperId(*T) == Id) return T.Get();
    return nullptr;
}

APlayerController* AGwangchonCart::FindWalkingPeer(APlayerController* Player)
{
    if (!IsValid(Player) || Player->GetNetMode() != NM_DedicatedServer) return nullptr;
    auto* PS = Player->GetPlayerState<APlayerState>();
    if (!IsValid(PS)) return nullptr;
    for (TActorIterator<AGwangchonCart> It(Player->GetWorld()); It; ++It)
    {
        if (It->State.Phase != ECartPhase::Restored || It->Now() >= It->State.Until) continue;
        auto* Self = It->FindHelper(PS->GetPlayerId());
        if (!Self || Self->GetOwner() != Player || Self->Invite.Mode != ECartPair::Walking) continue;
        auto* Other = It->FindHelper(Self->Invite.Peer);
        if (Other && Other->Invite.Mode == ECartPair::Walking && Other->Invite.Peer == PS->GetPlayerId())
            return Cast<APlayerController>(Other->GetOwner());
    }
    return nullptr;
}

void AGwangchonTask::SetPeer(ECartPair Mode, int32 Id)
{
    Invite.Mode = Mode;
    Invite.Peer = Id;
    Invite.Token = FGuid::NewGuid();
    ForceNetUpdate();
}

void AGwangchonTask::ResetInvite()
{
    Declined.Reset();
    Invite = {};
    ForceNetUpdate();
}

void AGwangchonCart::UpdateInvites()
{
    const bool Expired = Now() >= State.Until - RestoredSeconds + Window;
    for (auto& Weak : Tasks)
    {
        auto* T = Weak.Get();
        if (!T || !T->Invite.Token.IsValid()) continue;
        const int32 Id = HelperId(*T);
        const auto Mode = T->Invite.Mode;
        if (Id == INDEX_NONE || (Expired && Mode != ECartPair::Walking))
        {
            if (Mode == ECartPair::Sent || Mode == ECartPair::Received)
                UE_LOG(LogTemp, Display, TEXT("Freight offer closed helper=%d expired=%d"), Id, Expired);
            T->ResetInvite();
            continue;
        }
        auto* Peer = FindHelper(T->Invite.Peer);
        if (Mode != ECartPair::Free)
        {
            if (Peer && Peer->Invite.Peer == Id) continue;
            T->SetPeer(ECartPair::Free, INDEX_NONE);
        }
        if (Peer && Peer->Invite.Mode == ECartPair::Free && !T->Declined.Contains(T->Invite.Peer)) continue;
        int32 Next = INDEX_NONE;
        for (int32 Candidate : State.Helpers)
        {
            if (Id == Candidate || T->Declined.Contains(Candidate)) continue;
            auto* Other = FindHelper(Candidate);
            if (Other && Other->Invite.Mode == ECartPair::Free) { Next = Candidate; break; }
        }
        if (T->Invite.Peer != Next) T->SetPeer(ECartPair::Free, Next);
    }
}

void AGwangchonCart::Respond(AGwangchonTask& T, int32 Peer, bool Accept)
{
    const int32 Id = HelperId(T);
    auto* Other = FindHelper(Peer);
    const auto Mode = T.Invite.Mode;
    if (!HasAuthority() || State.Phase != ECartPhase::Restored || Id == INDEX_NONE || !Other ||
        Id == Peer || Peer != T.Invite.Peer || T.Declined.Contains(Peer) ||
        (Mode != ECartPair::Walking && Now() >= State.Until - RestoredSeconds + Window)) return;
    if (Mode == ECartPair::Free)
    {
        if (!Accept)
        {
            const int32 Start = State.Helpers.IndexOfByKey(Peer);
            for (int32 I = 1; I < State.Helpers.Num(); ++I)
            {
                const int32 Next = State.Helpers[(Start+I)%State.Helpers.Num()];
                auto* Choice = FindHelper(Next);
                if (Next != Id && Choice && Choice->Invite.Mode == ECartPair::Free && !T.Declined.Contains(Next))
                {
                    T.SetPeer(ECartPair::Free, Next);
                    break;
                }
            }
            return;
        }
        if (Other->Invite.Mode != ECartPair::Free || Other->Declined.Contains(Id)) return;
        T.SetPeer(ECartPair::Sent, Peer);
        Other->SetPeer(ECartPair::Received, Id);
    }
    else if (Other->Invite.Peer != Id) return;
    else if (!Accept)
    {
        T.Declined.Add(Peer);
        Other->Declined.Add(Id);
        T.SetPeer(ECartPair::Free, INDEX_NONE);
        Other->SetPeer(ECartPair::Free, INDEX_NONE);
    }
    else if (Mode == ECartPair::Received && Other->Invite.Mode == ECartPair::Sent)
    {
        T.SetPeer(ECartPair::Walking, Peer);
        Other->SetPeer(ECartPair::Walking, Id);
        ensure(FindWalkingPeer(Cast<APlayerController>(T.GetOwner())) == Other->GetOwner());
    }
    else return;
    UE_LOG(LogTemp, Display, TEXT("Freight companion %d peer=%d mode=%d"), Id, Peer, int(T.Invite.Mode));
}

void AGwangchonTask::ServerReply_Implementation(FGuid Expected, int32 Peer, bool Accept)
{
    if (Expected.IsValid() && Invite.Token == Expected && IsValid(Cart)) Cart->Respond(*this, Peer, Accept);
}

void AGwangchonTask::OnRep_Invite()
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !PC->IsLocalController()) return;
    if (!Invite.Token.IsValid() || Invite.Peer == INDEX_NONE)
    {
        DisableInput(PC);
        return;
    }
    const bool Setup = !InputComponent;
    EnableInput(PC);
    if (Setup && InputComponent)
    {
        InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &ThisClass::Confirm);
        InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ThisClass::Decline);
        InputComponent->BindKey(EKeys::U, IE_Pressed, this, &ThisClass::Cycle);
    }
}

bool AGwangchonTask::CanRespond() const
{
    auto* PC = Cast<APlayerController>(GetOwner());
    return PC && PC->GetPawn() && !PC->bShowMouseCursor && !PC->IsMoveInputIgnored() &&
        Invite.Token.IsValid() && Invite.Peer != INDEX_NONE;
}

void AGwangchonTask::Confirm()
{
    if (CanRespond() && (Invite.Mode == ECartPair::Free || Invite.Mode == ECartPair::Received))
        ServerReply(Invite.Token, Invite.Peer, true);
}

void AGwangchonTask::Decline()
{
    if (CanRespond() && Invite.Mode != ECartPair::Free) ServerReply(Invite.Token, Invite.Peer, false);
}

void AGwangchonTask::Cycle()
{
    if (CanRespond() && Invite.Mode == ECartPair::Free) ServerReply(Invite.Token, Invite.Peer, false);
}

void AGwangchonCart::DrawInvite(AHUD* HUD, APlayerController* PC, float X, float Y, float Scale)
{
    if (State.Helpers.Num() < 2) return;
    for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
    {
        if (It->GetOwner() != PC || It->Slot != 0 || !It->Invite.Token.IsValid()) continue;
        const auto& Offer = It->Invite;
        const int32 Index = State.Helpers.IndexOfByKey(Offer.Peer);
        if (!State.Names.IsValidIndex(Index)) return;
        FString Title = State.Names[Index].Left(12);
        FString Hint;
        switch (Offer.Mode)
        {
        case ECartPair::Free:
            Hint = State.Helpers.Num() > 2 ? TEXT("[Y] 동행 제안    [U] 다른 사람") : TEXT("[Y] 숲길 동행 제안");
            break;
        case ECartPair::Sent: Hint = TEXT("동행 응답 대기   [N] 취소"); break;
        case ECartPair::Received: Hint = TEXT("동행 제안   [Y] 수락   [N] 거절"); break;
        case ECartPair::Walking:
            Hint = TEXT("숲길 동행 중   [N] 그만 걷기");
            for (TActorIterator<APlayerState> PS(GetWorld()); PS; ++PS)
                if (PS->GetPlayerId() == Offer.Peer && PS->GetPawn())
                    Title += FString::Printf(TEXT("    %.0f m"), PC->GetPawn()->GetDistanceTo(PS->GetPawn()) / 100.f);
            break;
        }
        if (Offer.Mode != ECartPair::Walking)
            Title += FString::Printf(TEXT("    %d초"), FMath::Max(0,FMath::CeilToInt(State.Until - RestoredSeconds + Window - Now())));
        HUD->DrawRect(FLinearColor(.012f,.028f,.028f,.87f),X,Y,340*Scale,62*Scale);
        HUD->DrawText(Title,FLinearColor(.55f,1,.8f),X+14*Scale,Y+7*Scale,GEngine->GetMediumFont(),Scale);
        HUD->DrawText(Hint,FLinearColor::White,X+14*Scale,Y+32*Scale,GEngine->GetMediumFont(),Scale);
        return;
    }
}
