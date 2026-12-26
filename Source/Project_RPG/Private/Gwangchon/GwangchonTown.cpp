#include "GwangchonCart.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
    const FVector HearthDoor(-360,-625,72);
    // A local reading position above the counter keeps the fence out of frame.
    // Walking away closes the book without changing movement or input mode.
    void CloseBook(APlayerController& PC, AActor* Desk)
    {
        if (auto* View = Cast<ACameraActor>(PC.GetViewTarget()); View && View->GetOwner() == Desk)
        {
            PC.SetViewTargetWithBlend(PC.GetPawn(), .25f);
            View->SetLifeSpan(.4f);
        }
    }

    FString ShiftTime(int64 Seconds)
    {
        const auto Local = FDateTime::FromUnixTimestamp(Seconds) + (FDateTime::Now() - FDateTime::UtcNow());
        return Local.ToString(TEXT("%m/%d  %H:%M"));
    }
}

void AGwangchonCart::PresentTown()
{
    const bool Full = State.Phase == ECartPhase::Restored;
    const bool Delay = State.Phase == ECartPhase::Delayed;
    const bool Risk = State.Phase == ECartPhase::Danger;
    const bool Lit = Full || State.Phase == ECartPhase::Normal;
    const int32 Visual = int32(State.Phase) * 2 + int32(State.bWickReturned);
    if (!Oven.IsValid())
    {
        auto* Fire = NewObject<UPointLightComponent>(this);
        Fire->SetWorldLocation(HearthDoor);
        Fire->SetCastShadows(false);
        Fire->SetLightColor(FLinearColor(1,.32f,.055f));
        Fire->SetAttenuationRadius(455);
        Fire->RegisterComponent();
        Oven = Fire;
        Lamp->SetWorldLocation(FVector(668,490,180));
        Lamp->SetAttenuationRadius(360);
        if (auto* Sound = LoadObject<USoundBase>(nullptr,
            TEXT("/Game/Environment/Packs/RuinedCrypt/Audio/Torch_01/S_Torch_01_01_LoopMono.S_Torch_01_01_LoopMono")))
        {
            auto* Bed = NewObject<UAudioComponent>(this);
            Bed->bAutoActivate = false;
            Bed->SetWorldLocation(HearthDoor);
            Bed->SetSound(Sound);
            Bed->RegisterComponent();
            Hearth = Bed;
        }
    }
    if (auto* P = UGameplayStatics::GetPlayerPawn(this,0))
    {
        if (Page != INDEX_NONE && P->GetDistanceTo(this) > 225)
        {
            if (auto* PC = Cast<APlayerController>(P->GetController())) CloseBook(*PC,this);
            Page = INDEX_NONE;
        }
        if (Hearth.IsValid())
        {
            float Gain = Full ? .68f : Lit ? .25f : Risk ? .08f : 0;
            Gain *= FMath::Clamp(1.f - float(FVector::Dist2D(P->GetActorLocation(), HearthDoor)) / 1100, 0.f, 1.f);
            if (Gain > 0 && !Hearth->IsPlaying()) Hearth->Play();
            if (Gain == 0 && Hearth->IsPlaying()) Hearth->Stop();
            Hearth->SetVolumeMultiplier(Gain);
        }
    }
    const float Flicker = 1 + .07f*FMath::Sin(Now()*7) + .04f*FMath::Sin(Now()*13);
    Oven->SetIntensity((Full ? 15.f : Lit ? 4.f : Risk ? .75f : 0.f)*Flicker);
    if (Visual == LastVisual) return;

    int32 Total = 0, Shown = 0;
    // The town is a persistent level. Only change presentation, never authored collision.
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        const auto At = It->GetActorLocation();
        if (FMath::Abs(At.X) > 1600 || FMath::Abs(At.Y) > 1600) continue;
        UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
        if (!Mesh) continue;
        const FName Name = Mesh->GetFName();
        bool Show;
        if (It->ActorHasTag(TEXT("Freight.Delivered")))
        {
            Show = Full || (!Risk && !Delay && At.Y > 0 && At.Z < 60 && At.X > 350);
            ++Total;
            Shown += Show;
        }
        else if (It->ActorHasTag(TEXT("Freight.Delayed"))) Show = Risk || Delay;
        else if (Name == TEXT("SM_MillSacks")) Show = !Delay && (!Risk || At.Y < 0);
        else if (Name == TEXT("SM_RoundsHemp")) Show = !Delay;
        else if (Name == TEXT("SM_HearthSmoke")) Show = Lit;
        else if (Name == TEXT("SM_KilnAmber")) Show = !Delay;
        else continue;
        It->SetActorHiddenInGame(!Show);
    }
    for (TActorIterator<APointLight> It(GetWorld()); It; ++It)
        if (FVector::Dist(It->GetActorLocation(), HearthDoor) < 45) It->SetActorHiddenInGame(!Lit);

    Lamp->SetLightColor(State.bWickReturned ? FLinearColor(1,.76f,.25f) :
        Risk || Delay ? FLinearColor(1,.08f,.015f) : FLinearColor(1,.5f,.13f));
    Lamp->SetIntensity(State.bWickReturned ? 9 : Risk || Delay ? 6 : Full ? 4 : 1);
    if (LastVisual != INDEX_NONE && (Full || Risk))
        if (auto* Cue = LoadObject<USoundBase>(nullptr, Full ?
            TEXT("/Game/Audio/Interface_And_Item_Sounds/WAV/Musical_Click_01.Musical_Click_01") :
            TEXT("/Game/Audio/Interface_And_Item_Sounds/WAV/Gong_01.Gong_01")))
            UGameplayStatics::PlaySound2D(this, Cue, .32f, Full ? 1.f : .8f);
    LastVisual = Visual;
    UE_LOG(LogTemp, Display, TEXT("Freight town=%d round=%d reply=%d stock=%d/%d hearth=%d"),
        int(State.Phase), State.Round, State.bWickReturned, Shown, Total, Hearth.IsValid());
}

void AGwangchonCart::TurnPage()
{
    if (Now() - LastTurn < .3f) return;
    LastTurn = Now();
    if (++Page >= FMath::Max(1, State.Journal.Num())) Page = INDEX_NONE;
    if (auto* PC = UGameplayStatics::GetPlayerController(this,0))
    {
        if (Page == INDEX_NONE) CloseBook(*PC,this);
        else if (Page == 0 && PC->GetPawn() && PC->GetViewTarget() == PC->GetPawn())
        {
            FActorSpawnParameters Params;
            Params.Owner = this;
            if (auto* View = GetWorld()->SpawnActor<ACameraActor>(FVector(705,467,205),FRotator(-46,90,0),Params))
            {
                View->GetCameraComponent()->SetFieldOfView(72);
                PC->SetViewTargetWithBlend(View,.26f);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Freight ledger page=%d records=%d"), Page, State.Journal.Num());
}

void AGwangchonCart::DrawLedger(AHUD* HUD, UCanvas* Canvas, APlayerController* PC)
{
    const APawn* P = PC->GetPawn();
    const float Range = P->GetDistanceTo(this);
    const bool NearBread = FVector::Dist2D(P->GetActorLocation(), HearthDoor) < 580;
    const float S = FMath::Clamp(Canvas->SizeY/760.f,.72f,1.6f);
    const FLinearColor Honey(1,.7f,.28f), Cream(1,.94f,.78f), Green(.53f,1,.72f);
    const bool Risk = State.Phase == ECartPhase::Danger;
    const bool Late = State.Phase == ECartPhase::Delayed;
    const bool Full = State.Phase == ECartPhase::Restored;
    const int32 Left = FMath::Max(0,FMath::CeilToInt(State.Until-Now()));
    if (Page == INDEX_NONE)
    {
        if (Range > 710 && !NearBread) return;
        const TCHAR* Voice = State.bAwaiting ? TEXT("운송소에서 교대 소식을 기다리고 있어요.") :
            Risk ? TEXT("숲에서 짐승 울음이… 붉은 천막 쪽이에요!") :
            Late ? TEXT("수레가 늦네요. 오늘 몫은 남겨 뒀어요.") :
            State.bWickReturned ? TEXT("심지가 돌아왔어요. 다음 교대가 떠났대요.") :
            Full ? TEXT("막 구운 빵이에요! 장부에 답장할 일이 있대요.") :
            TEXT("다음 밀가루는 숲길로 와요. 저울 옆 장부를 보세요.");
        // Keep the storefront above the caption and the portal notice below it.
        const float X = 24*S, Y = Canvas->SizeY*.58f;
        HUD->DrawRect(FLinearColor(.035f,.024f,.014f,.87f),X,Y,416*S,68*S);
        HUD->DrawRect(Honey,X,Y,3*S,68*S);
        HUD->DrawText(Range <= 165 ? TEXT("[G]   미라의 운송 장부 펼치기") :
            NearBread ? TEXT("밀 이삭 제빵소   /   오늘의 소식") : TEXT("운송 창고   /   저울 옆에 펼쳐진 장부"),
            Honey,X+15*S,Y+8*S,GEngine->GetMediumFont(),S);
        HUD->DrawText(Voice,Cream,X+15*S,Y+35*S,GEngine->GetMediumFont(),S);
        return;
    }

    const float X = 30*S, Y = Canvas->SizeY*.29f;
    auto Line = [&](int32 Offset, const FString& Text, FLinearColor Ink, float Size=1.f)
    {
        HUD->DrawText(Text, Ink, X+24*S, Y+Offset*S,GEngine->GetMediumFont(),Size*S);
    };
    HUD->DrawRect(FLinearColor(.042f,.022f,.012f,.96f),X,Y,465*S,267*S);
    HUD->DrawRect(Honey,X+6*S,Y,2*S,267*S);
    HUD->DrawRect(FLinearColor(.54f,.33f,.14f,.8f),X+24*S,Y+99*S,410*S,S);
    Line(14,TEXT("광촌    /    밀가루 운송 장부"),Honey,1.18f);
    FString Status = State.bAwaiting ? TEXT("교대 소식을 기다리는 중") :
        Risk ? TEXT("짐승 습격    ·    숲길 붉은 천막 아래 수레가 기울었다") :
        Late ? TEXT("운송 지연    ·    짐꾼 철수, 다음 교대 준비 중") :
        Full ? TEXT("운송 재개    ·    모험가들이 짐을 지켰다") : TEXT("정상 운송    ·    비축분을 풀고 다음 입고를 기다린다");
    Line(47,Status,Cream);
    Line(73,Full && !State.bWickReturned ? TEXT("물가 샛길의 부들을 꼬아 수레 앞 등불에 끼울 것.") :
        Full ? TEXT("물가의 등불이 다시 밝아졌다.") :
        Risk || Late ? FString::Printf(TEXT("광장 동문 너머 숲길    ·    교대까지 %d초"),Left) :
        TEXT("광장 동문 너머    /    숲 외곽 교역소에서 입고"),Honey);
    if (State.Journal.IsValidIndex(Page))
    {
        const auto& E = State.Journal[Page];
        Line(112,FString::Printf(TEXT("제 %d차    %s   숲길 습격"),E.Number,*ShiftTime(E.Started)),Honey);
        Line(142, ShiftTime(E.Delivered) + (E.bRescued ? TEXT("   구조된 수레에서 밀가루 세 포대 입고") :
            TEXT("   짐꾼의 우회 보급으로 비축분 확보")), Cream);
        Line(175, E.Answered ? ShiftTime(E.Answered)+TEXT("   모험가가 새 심지를 돌려보냈다.") :
            E.bRescued ? TEXT("물가 등불의 심지가 짧아졌다.") : TEXT("우회로로 들어온 짐만 인수했다."),Green);
        if (E.Answered) Line(200,TEXT("다음 교대가 등불을 따라 샛길로 나갔다."),Green);
    }
    else Line(129,TEXT("아직 입고 도장이 없다. 다음 교대가 기록할 자리다."),Cream);
    Line(233,Page + 1 < State.Journal.Num() ? TEXT("[G]   앞장으로       ·       자리를 뜨면 덮기") :
        TEXT("[G]   장부 덮기"), Honey,.9f);
}
