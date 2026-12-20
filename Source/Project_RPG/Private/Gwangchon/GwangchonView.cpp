#include "GwangchonCart.h"
#include "Components/PointLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
    void CartSound(UWorld* World, const TCHAR* Path, FVector At, float Gain, float Pitch)
    {
        if (auto* S = LoadObject<USoundBase>(nullptr, Path))
            UGameplayStatics::PlaySoundAtLocation(World, S, At, Gain, Pitch);
    }
}

void AGwangchonCart::Present()
{
    if (Loaded.IsEmpty())
    {
        for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("Freight.Delivered"))) Loaded.Add(*It);
            if (It->ActorHasTag(TEXT("Freight.Delayed"))) Delayed.Add(*It);
        }
        if (Loaded.IsEmpty()) return;
    }
    const bool Repaired = State.Phase == ECartPhase::Restored;
    const bool Trouble = State.Phase == ECartPhase::Danger;
    const int32 Visual = (int32(State.Phase) << 8) | (State.Wave << 4) | State.Secured;
    const auto* P = UGameplayStatics::GetPlayerPawn(this, 0);
    const float Gain = P ? FMath::Clamp(1.2f - P->GetDistanceTo(this)/2600.f, 0.f, 1.f) : 0.f;
    if (Visual != LastVisual)
    {
        const bool Tidy = Repaired || State.Phase == ECartPhase::Normal;
        for (auto& A : Delayed) if (A.IsValid()) A->SetActorHiddenInGame(Tidy || (State.Secured & 1));
        for (auto& A : Loaded) if (A.IsValid())
        {
            const auto At = A->GetActorLocation();
            const int32 Side = At.X < 57200 ? 1 : 2;
            A->SetActorHiddenInGame(At.Y < 700 ? !Repaired : !(Tidy || (State.Secured & Side)));
        }
        if (LastVisual != INDEX_NONE && Gain > 0)
        {
            if (Repaired)
                CartSound(GetWorld(), TEXT("/Game/Audio/Interface_And_Item_Sounds/WAV/Special_Musical_01.Special_Musical_01"), GetActorLocation(), Gain, .82f);
            else if (State.Phase == ECartPhase::Delayed)
                CartSound(GetWorld(), TEXT("/Game/Audio/Interface_And_Item_Sounds/WAV/Gong_01.Gong_01"), GetActorLocation(), Gain, .65f);
            else if (Trouble && (Visual >> 4) != (LastVisual >> 4))
                CartSound(GetWorld(), TEXT("/Game/Audio/Creatures/Guardian/SW_Guardian_Roar02.SW_Guardian_Roar02"), GetActorLocation(), Gain, .9f);
        }
        LastVisual = Visual;
        UE_LOG(LogTemp, Display, TEXT("Freight view=%d wave=%d lash=%d loaded=%d delayed=%d"),
            int(State.Phase), State.Wave, State.Secured, Loaded.Num(), Delayed.Num());
    }
    if (Trouble && Gain > 0 && Now() > NextSound)
    {
        NextSound = Now() + 7.5f;
        CartSound(GetWorld(), TEXT("/Game/Audio/Character/Footsteps/SW_Footstep_Wood_03.SW_Footstep_Wood_03"), GetActorLocation(), .6f*Gain, .44f);
    }
    Lamp->SetIntensity(Repaired ? 2600.f + 150.f*FMath::Sin(6.f*Now()) : 0);
}

void AGwangchonCart::Draw(AHUD* HUD, UCanvas* Canvas)
{
    if (!HUD || HUD->GetWorld() != GetWorld() || !HUD->bShowHUD || !Canvas) return;
    auto* PC = HUD->GetOwningPlayerController();
    APawn* P = PC ? PC->GetPawn() : nullptr;
    if (!P || P->GetDistanceTo(this) > 1650 || State.Phase == ECartPhase::Normal) return;
    const float Scale = FMath::Clamp(Canvas->SizeY/820.f, .78f, 1.4f);
    const float X = 22*Scale, Y = Canvas->SizeY*.29f;
    const FLinearColor Gold(1,.68f,.24f);
    const FLinearColor Mint(.43f,1,.75f);
    const int32 Seconds = FMath::Max(0,FMath::CeilToInt(State.Until - Now()));
    const bool Helped = P->GetPlayerState() && State.Helpers.Contains(P->GetPlayerState()->GetPlayerId());
    const bool Done = State.Phase == ECartPhase::Restored;
    const bool Danger = State.Phase == ECartPhase::Danger;
    auto Line = [&](int32 Row, const FString& S, FLinearColor Color)
    {
        HUD->DrawText(S, Color, X+14*Scale, Y+(9+Row*25)*Scale, GEngine->GetMediumFont(), Scale);
    };
    HUD->DrawRect(FLinearColor(.017f,.024f,.026f,.84f), X,Y, 300*Scale, 91*Scale);
    HUD->DrawRect(Done ? Mint : Gold, X,Y, 3*Scale, 91*Scale);
    Line(0,FString::Printf(TEXT("광촌의 밀가루 수레     %02d:%02d"), Seconds/60, Seconds%60), Done ? Mint : Gold);
    if (Danger)
    {
        Line(1,FString::Printf(TEXT("남은 짐 %d    습격 %d / 2    적 %d    %s"),
            2-FMath::CountBits(uint32(State.Secured)), State.Wave, State.Threats, Helped ? TEXT("참여") : TEXT("")), FLinearColor::White);
        FString Hint = State.Secured == 3 ? TEXT("남은 짐승을 몰아내세요") : TEXT("수레 앞과 뒤의 포대를 묶으세요");
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || !Available(**It)) continue;
            if (It->CanOfferInteraction()) Hint = TEXT("[G]  포대 고정  ·  2초");
            FVector2D Screen;
            if (P->GetDistanceTo(*It) <= 900 && PC->ProjectWorldLocationToScreen(It->GetActorLocation(), Screen))
                HUD->DrawText(It->Slot ? TEXT("◇ 뒷짐") : TEXT("◇ 앞짐"), It->CanOfferInteraction() ? Mint : Gold,
                    Screen.X - 20*Scale, Screen.Y - 48*Scale, GEngine->GetMediumFont(), Scale);
        }
        Line(2,Hint,Mint);
    }
    else if (Done)
    {
        Line(1,Helped ? TEXT("운송 재개  ·  함께 지켜 낸 밀가루") : TEXT("운송 재개  ·  모험가들이 지킨 짐"),Mint);
        Line(2,FString::Join(State.Names,TEXT(" · ")).Left(26), FLinearColor::White);
    }
    else
    {
        Line(1,TEXT("운송 지연  ·  잠시 뒤 다시 도전하세요"), FLinearColor::White);
        Line(2,TEXT("교역소로 가는 길은 열려 있습니다"),Mint);
    }
}