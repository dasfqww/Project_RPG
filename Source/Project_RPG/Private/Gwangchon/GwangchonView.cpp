#include "GwangchonCart.h"
#include "Components/PointLightComponent.h"
#include "Engine/Canvas.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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

void AGwangchonCart::DressBank()
{
    auto Dress = [&](const TCHAR* MeshPath, FVector At, float Scale)
    {
        if (auto* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
        {
            auto* Prop = NewObject<UStaticMeshComponent>(this);
            Prop->SetCanEverAffectNavigation(false);
            Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Prop->SetStaticMesh(Mesh);
            Prop->SetWorldLocation(At);
            Prop->SetWorldScale3D(FVector(Scale));
            Prop->RegisterComponent();
        }
    };
    const FVector Bank(54615,-1820,220);
    for (const auto* Mesh : {
        TEXT("/Game/Maps/RegionTravel/Gwangchon/Autumn/SM_RushCedar.SM_RushCedar"),
        TEXT("/Game/Maps/RegionTravel/Gwangchon/Autumn/SM_RushFoliage.SM_RushFoliage") })
    {
        Dress(Mesh, Bank, 1.35f);
        Dress(Mesh, Bank + FVector(-72, -13, 0), .93f);
        Dress(Mesh, Bank + FVector(65, -32, 0), 1.12f);
    }
    const FVector Stand(56710,365,15);
    Dress(TEXT("/Game/Maps/RegionTravel/Gwangchon/SM_PackLantern.SM_PackLantern"), Stand, 1.15f);
    Beacon = NewObject<UPointLightComponent>(this);
    Beacon->SetWorldLocation(Stand + FVector(0,0,153));
    Beacon->SetCastShadows(false);
    Beacon->SetLightColor(FLinearColor(1,.43f,.09f));
    Beacon->SetAttenuationRadius(600);
    Beacon->SetIntensity(0);
    Beacon->RegisterComponent();
}

// Keep the authored collision and navigation in place. Only the visible
// carriage tilts. The hanging lamp pivots at the top of its mesh bounds.
void AGwangchonCart::AnimateWagon()
{
    if (!Coach.IsValid()) return;
    const bool Lean = State.Phase == ECartPhase::Danger || State.Phase == ECartPhase::Delayed;
    const float Loose = Lean ? 2.f - FMath::CountBits(uint32(State.Secured)) : 0.f;
    const float Time = Now();
    const float Age = FMath::Max(0.f, Time - SettleAt);
    const float Bob = Age < 2.5f ? FMath::Exp(-1.7f*Age)*FMath::Sin(Age*10.f) : 0.f;
    const float Target = Loose*(2.9f + .24f*FMath::Sin(Time*3.6f));
    Roll = FMath::Lerp(Roll, Target, .42f);
    FTransform Pose = RestPose;
    Pose.ConcatenateRotation(FQuat(RestPose.GetUnitAxis(EAxis::X), FMath::DegreesToRadians(Roll + Bob)));
    Pose.AddToTranslation(FVector(0, 0, .88f*Roll + Bob*3));
    Coach->SetWorldTransform(Pose);
    if (Swing.IsValid())
    {
        const auto Bounds = Swing->GetStaticMesh()->GetBounds();
        const float Scale = 17.f/FMath::Max(float(Bounds.BoxExtent.Z),1.f);
        const auto Hinge = Pose.TransformPosition(FVector(74,-69,191));
        const float Angle = (.055f + .09f*Loose)*FMath::Sin(Time*4.1f) + .18f*Bob;
        const FQuat Rotation = Pose.GetRotation()*FQuat(FVector::ForwardVector, Angle);
        Swing->SetWorldTransform(FTransform(Rotation,
            Hinge - Rotation.RotateVector((Bounds.Origin + FVector(0,0,Bounds.BoxExtent.Z))*Scale), FVector(Scale)));
    }
}

void AGwangchonCart::Present()
{
    if (Loaded.IsEmpty())
    {
        for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("Freight.Delivered"))) Loaded.Add(*It);
            auto* Body = It->GetStaticMeshComponent();
            if (!Coach.IsValid() && Body && Body->GetStaticMesh() && It->GetDistanceTo(this) < 400 &&
                Body->GetStaticMesh()->GetFName() == TEXT("SM_FlourWagon"))
            {
                auto Part = [&](UStaticMesh* Mesh)
                {
                    auto* Piece = NewObject<UStaticMeshComponent>(this);
                    Piece->SetCanEverAffectNavigation(false);
                    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Piece->SetStaticMesh(Mesh);
                    Piece->SetWorldTransform(Body->GetComponentTransform());
                    Piece->RegisterComponent();
                    return Piece;
                };
                Coach = Part(Body->GetStaticMesh());
                RestPose = Body->GetComponentTransform();
                for (int32 Index = 0; Index < Body->GetNumMaterials(); ++Index)
                    Coach->SetMaterial(Index, Body->GetMaterial(Index));
                Body->SetVisibility(false);
                if (auto* Lantern = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/Packs/RuinedCrypt/Environment/Lantern_01/sm_Lantern_01_01.sm_Lantern_01_01")))
                    Swing = Part(Lantern);
                UE_LOG(LogTemp, Display, TEXT("Freight carriage ready lamp=%d"), Swing.IsValid());
            }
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
        if (Repaired && LastVisual != INDEX_NONE) SettleAt = Now();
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
    if (Gain > 0) AnimateWagon();
    if (Trouble && Gain > 0 && Now() > NextSound)
    {
        NextSound = Now() + 7.5f;
        CartSound(GetWorld(), TEXT("/Game/Audio/Character/Footsteps/SW_Footstep_Wood_03.SW_Footstep_Wood_03"), GetActorLocation(), .6f*Gain, .44f);
    }
    if (Beacon)
        Beacon->SetIntensity(Repaired && State.bWickReturned ? 4000.f + 200.f*FMath::Sin(5.f*Now()) : 0.f);
    Lamp->SetIntensity(Repaired ? 2600.f + 150.f*FMath::Sin(6.f*Now()) : 0);
}

void AGwangchonCart::Draw(AHUD* HUD, UCanvas* Canvas)
{
    if (!HUD || HUD->GetWorld() != GetWorld() || !HUD->bShowHUD || !Canvas) return;
    auto* PC = HUD->GetOwningPlayerController();
    APawn* P = PC ? PC->GetPawn() : nullptr;
    if (!P) return;
    const bool Bank = FVector::Dist2D(P->GetActorLocation(), FVector(54615,-1820,320)) < 510;
    if (!Bank && (P->GetDistanceTo(this) > 1650 || State.Phase == ECartPhase::Normal)) return;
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
    if (Bank)
    {
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || It->Slot != 2) continue;
            Line(0,TEXT("물가의 부들  ·  등심지"),Gold);
            const TCHAR* Steps[] = { TEXT("부들로 길가의 등불을 밝혀 보세요"), TEXT("부들 섬유 1개  →  등심지 1개"),
                TEXT("등심지 1개  ·  수레가 복구되면"), TEXT("길가의 등불을 밝혔습니다") };
            Line(1, Steps[FMath::Min(int32(It->Wick),3)], FLinearColor::White);
            if (It->Wick == 2) Line(2,TEXT("수레 앞짐 옆에서 심지 전달"),Mint);
            else if (It->Wick < 2)
                Line(2,It->CanOfferInteraction() ? FString(TEXT("[G]  ")) + It->Prompt() : FString(TEXT("물가의 부들에 다가가세요")),Mint);
            break;
        }
        return;
    }
    HUD->DrawRect(Done ? Mint : Gold, X,Y, 3*Scale, 91*Scale);
    Line(0,FString::Printf(TEXT("광촌의 밀가루 수레     %02d:%02d"), Seconds/60, Seconds%60), Done ? Mint : Gold);
    if (Danger)
    {
        Line(1,FString::Printf(TEXT("남은 짐 %d    습격 %d / 2    적 %d    %s"),
            2-FMath::CountBits(uint32(State.Secured)), State.Wave, State.Threats, Helped ? TEXT("참여") : TEXT("")), FLinearColor::White);
        FString Hint = State.Secured == 3 ? TEXT("남은 짐승을 몰아내세요") : TEXT("수레 앞과 뒤의 포대를 묶으세요");
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || It->Slot >= 2 || !Available(**It)) continue;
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

        FString Hint = State.bWickReturned ? TEXT("물가의 심지로 길가도 밝혔습니다") : TEXT("물가 샛길에서 등심지를 만들어 보세요");
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
            if (It->GetOwner() == PC && It->Slot == 3 && It->Wick == 2)
                Hint = It->CanOfferInteraction() ? TEXT("[G]  운송 등불에 심지 끼우기") : TEXT("수레 앞짐 옆에서 심지 전달");
        Line(1,FString(Helped ? TEXT("참여 성공  ·  ") : TEXT("운송 재개  ·  ")) + FString::Join(State.Names,TEXT(" · ")).Left(19),Mint);
        Line(2,Hint, FLinearColor::White);
    }
    else
    {
        Line(1,TEXT("운송 지연  ·  잠시 뒤 다시 도전하세요"), FLinearColor::White);
        Line(2,TEXT("교역소로 가는 길은 열려 있습니다"),Mint);
    }
}