#include "GwangchonCart.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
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
#include "Manager/UIManager.h"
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
    // A single local bed along the reeds and clearing. Keep loading off the
    // approach path and lower the bed while the guardian is attacking.
    if (auto* Ambience = LoadObject<USoundBase>(nullptr, TEXT("/Game/Environment/Packs/RuinedCrypt/Audio/Ambient_01/S_Ambient_01_01_SwampForestNightLoop.S_Ambient_01_01_SwampForestNightLoop")))
    {
        auto* Sound = NewObject<UAudioComponent>(this);
        Sound->bAutoActivate = false;
        Sound->bAllowSpatialization = false;
        Sound->SetSound(Ambience);
        Sound->RegisterComponent();
        Forest = Sound;
    }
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
    const float Step = LastPose < 0 ? .1f : FMath::Clamp(Time-LastPose, 0.f, .1f);
    LastPose = Time;
    Roll = FMath::Lerp(Roll, Target, 1.f-FMath::Exp(-5.45f*Step));
    FTransform Pose = RestPose;
    Pose.ConcatenateRotation(FQuat(RestPose.GetUnitAxis(EAxis::X), FMath::DegreesToRadians(Roll + Bob)));
    Pose.AddToTranslation(FVector(0, 0, .88f*Roll + Bob*3));
    Coach->SetWorldTransform(Pose);
    for (auto& Load : Cargo)
    {
        auto* Mesh = Load.Mesh.Get();
        if (!Mesh || !Mesh->IsVisible()) continue;
        FTransform Seat = Load.Rest * Pose;
        const float T = FMath::Clamp((Time - LashAt[Load.Side]) / .65f, 0.f, 1.f);
        const float Lift = FMath::Sin(T * UE_PI);
        Seat.AddToTranslation(FVector(0, -62 * FMath::Square(1.f-T), 34*Lift-25*(1.f-T)));
        Mesh->SetWorldTransform(Seat);
    }
    if (Swing.IsValid())
    {
        const auto Bounds = Swing->GetStaticMesh()->GetBounds();
        const float Scale = 17.f/FMath::Max(float(Bounds.BoxExtent.Z),1.f);
        const auto Hinge = Pose.TransformPosition(FVector(74,-69,191));
        Lamp->SetWorldLocation(Hinge + FVector(0,0,-23));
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
            // Rekindle the roadside lantern already on the map. A second pole
            // here used to fill the melee camera when circling the front load.
            if (!Beacon && Body && Body->IsVisible() && Body->GetStaticMesh() &&
                Body->GetStaticMesh()->GetFName() == TEXT("SM_PackLantern") && It->GetDistanceTo(this) < 450)
            {
                Beacon = NewObject<UPointLightComponent>(this);
                Beacon->SetupAttachment(Body);
                Beacon->SetCastShadows(false);
                Beacon->SetLightColor(FLinearColor(1,.43f,.09f));
                Beacon->SetAttenuationRadius(520);
                Beacon->SetIntensity(0);
                Beacon->RegisterComponent();
                Beacon->SetWorldLocation(It->GetActorLocation() + FVector(0,0,153));
            }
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
                Originals.Add(Body);
                Body->SetVisibility(false);
                if (auto* Lantern = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Environment/Packs/RuinedCrypt/Environment/Lantern_01/sm_Lantern_01_01.sm_Lantern_01_01")))
                    Swing = Part(Lantern);
                UE_LOG(LogTemp, Display, TEXT("Freight carriage ready lamp=%d"), Swing.IsValid());
            }
            if (It->ActorHasTag(TEXT("Freight.Delayed"))) Delayed.Add(*It);
        }
        if (Loaded.IsEmpty() || !Coach.IsValid()) return;
        for (auto& A : Loaded)
        {
            auto* Actor = Cast<AStaticMeshActor>(A.Get());
            if (!Actor || Actor->GetActorLocation().Y < 700) continue;
            auto* Body = Actor->GetStaticMeshComponent();
            if (!Body || !Body->GetStaticMesh()) continue;
            auto* Mesh = NewObject<UStaticMeshComponent>(this);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetStaticMesh(Body->GetStaticMesh());
            for (int32 I=0; I<Body->GetNumMaterials(); ++I) Mesh->SetMaterial(I, Body->GetMaterial(I));
            Mesh->SetWorldTransform(Body->GetComponentTransform());
            Mesh->RegisterComponent();
            Originals.Add(Body);
            Body->SetVisibility(false);
            Cargo.Add({ Mesh, Body->GetComponentTransform().GetRelativeTransform(RestPose), Actor->GetActorLocation().X < 57200 ? 0 : 1 });
        }
        // Only the camera probe passes through the carriage. Walking, attacks and
        // interaction traces continue to use the authored shapes.
        for (auto& Weak : Originals)
        {
            auto* Body = Weak.Get();
            if (Body && Body->GetCollisionResponseToChannel(ECC_Camera) == ECR_Block)
            {
                CameraBlockers.Add(Body);
                Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
            }
        }
    }
    const bool Repaired = State.Phase == ECartPhase::Restored;
    const bool Trouble = State.Phase == ECartPhase::Danger;
    const int32 Visual = (int32(State.Phase) << 8) | (State.Wave << 4) | State.Secured;
    const auto* P = UGameplayStatics::GetPlayerPawn(this, 0);
    const float Gain = P ? FMath::Clamp(1.2f - P->GetDistanceTo(this)/2600.f, 0.f, 1.f) : 0.f;
    if (Forest.IsValid())
    {
        const float Bank = P ? FMath::Clamp(1.1f - FVector::Dist2D(P->GetActorLocation(), FVector(54615,-1820,220))/2200.f, 0., 1.) : 0;
        const float Level = FMath::Max(Bank * .22f, Gain * (Trouble ? .075f : .15f));
        if (Level > .002f)
        {
            Forest->SetVolumeMultiplier(Level);
            if (!Forest->IsPlaying()) Forest->Play();
        }
        else if (Forest->IsPlaying()) Forest->Stop();
    }
    const bool Changed = Visual != LastVisual;
    if (Changed)
    {
        if (Repaired && LastVisual != INDEX_NONE) SettleAt = Now();
        const bool Tidy = Repaired || State.Phase == ECartPhase::Normal;
        for (auto& A : Delayed) if (A.IsValid())
            A->SetActorHiddenInGame(Tidy || (State.Secured & (A->GetActorLocation().X < 57200 ? 1 : 2)));
        for (const auto& Load : Cargo)
            if (Load.Mesh.IsValid()) Load.Mesh->SetVisibility(Tidy || (State.Secured & (1 << Load.Side)));
        for (int32 Side=0; Side<2; ++Side)
        {
            const int32 Bit = 1 << Side;
            if (LastVisual == INDEX_NONE || !(State.Secured & Bit) || (LastVisual & Bit)) continue;
            LashAt[Side] = SettleAt = Now();
            if (Gain > 0)
                CartSound(GetWorld(), TEXT("/Game/Audio/Character/Footsteps/SW_Footstep_Wood_01.SW_Footstep_Wood_01"),
                    GetActorLocation(), Gain, .72f);
        }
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
        if (!Repaired) bLastWick = false;
        UE_LOG(LogTemp, Display, TEXT("Freight view=%d wave=%d lash=%d loaded=%d delayed=%d"),
            int(State.Phase), State.Wave, State.Secured, Loaded.Num(), Delayed.Num());
    }
    if (bLastWick != State.bWickReturned)
    {
        bLastWick = State.bWickReturned;
        if (bLastWick && Gain > 0)
            CartSound(GetWorld(), TEXT("/Game/Audio/Interface_And_Item_Sounds/WAV/Musical_Click_01.Musical_Click_01"),
                GetActorLocation(), .74f*Gain, 1.18f);
        UE_LOG(LogTemp, Display, TEXT("Freight beacon=%d"), bLastWick);
    }
    if (Gain > 0 || Changed) AnimateWagon();
    ClearSightline();
    const bool Nearby = P && P->GetDistanceTo(this) < 3100;
    if (((Trouble && Gain > 0) || (Nearby && State.Phase == ECartPhase::Normal && Now() >= State.Until)) && Now() > NextSound)
    {
        NextSound = Now() + 7.5f;
        CartSound(GetWorld(), TEXT("/Game/Audio/Character/Footsteps/SW_Footstep_Wood_03.SW_Footstep_Wood_03"), GetActorLocation(), .3f+.36f*Gain, .44f);
    }
    if (Beacon)
        Beacon->SetIntensity(Repaired && State.bWickReturned ? 4000.f + 200.f*FMath::Sin(5.f*Now()) : 0.f);
    Lamp->SetIntensity(Repaired ? 2600.f + 150.f*FMath::Sin(6.f*Now()) :
        Trouble ? 650.f + 160.f*FMath::Sin(4.f*Now()) : 0.f);
}

void AGwangchonCart::RestoreWagon()
{
    if (Forest.IsValid()) Forest->Stop();
    if (Beacon && Beacon->GetAttachParent()) Beacon->GetAttachParent()->SetVisibility(true);
    for (auto& Body : CameraBlockers)
        if (Body.IsValid()) Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
    for (auto& Body : Originals)
        if (Body.IsValid()) Body->SetVisibility(true);
}

void AGwangchonCart::ClearSightline()
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    APawn* P = PC ? PC->GetPawn() : nullptr;
    if (!Coach.IsValid() || !P || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const FVector Focus = P->GetActorLocation() + FVector(0,0,38);
    if (auto* Stand = Beacon ? Beacon->GetAttachParent() : nullptr)
    {
        const FBox Pole = Stand->Bounds.GetBox().ExpandBy(Stand->IsVisible() ? 5. : 15.);
        const bool Blocked = Pole.IsInside(Eye) || FMath::LineBoxIntersection(Pole, Eye, Focus, Focus-Eye);
        if (Stand->IsVisible() == Blocked) Stand->SetVisibility(!Blocked);
    }
    const FBox Bounds = Coach->Bounds.GetBox().ExpandBy(bCutaway ? 13. : 3.);
    const bool Hide = Bounds.IsInside(Eye) ||
        FMath::LineBoxIntersection(Bounds, Eye, Focus, Focus-Eye);
    if (Hide == bCutaway) return;
    bCutaway = Hide;
    Coach->SetHiddenInGame(Hide);
    if (Swing.IsValid()) Swing->SetHiddenInGame(Hide);
    for (auto& Load : Cargo)
        if (Load.Mesh.IsValid()) Load.Mesh->SetHiddenInGame(Hide);
}

void AGwangchonCart::Draw(AHUD* HUD, UCanvas* Canvas)
{
    if (!HUD || HUD->GetWorld() != GetWorld() || !HUD->bShowHUD || !Canvas) return;
    auto* PC = HUD->GetOwningPlayerController();
    APawn* P = PC ? PC->GetPawn() : nullptr;
    // Leave the current ledger page intact while a local panel covers the HUD.
    if (!P || UUIManager::Get(PC)->HasUIOpen()) return;
    if (bTown)
    {
        DrawLedger(HUD, Canvas, PC);
        return;
    }
    const bool Bank = FVector::Dist2D(P->GetActorLocation(), FVector(54615,-1820,320)) < 510;

    const float Scale = FMath::Clamp(Canvas->SizeY/715.f, .85f, 1.55f);
    const float X = 22*Scale, Y = Canvas->SizeY*.29f;
    if (State.Phase == ECartPhase::Restored) DrawInvite(HUD, PC, X, Y + 108*Scale, Scale);
    const float Range = P->GetDistanceTo(this);
    const bool Approaching = State.Phase == ECartPhase::Normal && Now() >= State.Until &&
        Range > 1960 && Range < 3100;
    if (!Bank && State.bAwaiting && Range < 2000)
    {
        HUD->DrawText(TEXT("운송소에서 소식을 기다리는 중…"), FLinearColor::White, X,Y,GEngine->GetMediumFont(),Scale);
        return;
    }
    if (!Bank && !Approaching && (Range > 1900 || State.Phase == ECartPhase::Normal)) return;
    const FLinearColor Gold(1,.68f,.24f);
    const FLinearColor Mint(.43f,1,.75f);
    const int32 Seconds = FMath::Max(0,FMath::CeilToInt(State.Until - Now()));
    const int32 Helper = P->GetPlayerState() ? State.Helpers.IndexOfByKey(P->GetPlayerState()->GetPlayerId()) : INDEX_NONE;
    const bool Helped = Helper != INDEX_NONE;
    const bool Done = State.Phase == ECartPhase::Restored;
    const bool Danger = State.Phase == ECartPhase::Danger;
    auto Line = [&](int32 Row, const FString& S, FLinearColor Color)
    {
        HUD->DrawText(S, Color, X+14*Scale, Y+(9+Row*25)*Scale, GEngine->GetMediumFont(), Scale);
    };
    if (!Bank && Approaching)
    {
        HUD->DrawRect(FLinearColor(.022f,.028f,.022f,.88f), X,Y, 320*Scale, 61*Scale);
        Line(0,TEXT("숲길 너머에서 나무가 삐걱댄다"),Gold);
        Line(1,TEXT("붉은 천막 아래 수레가 기울고 있다"), FLinearColor::White);
        return;
    }
    HUD->DrawRect(FLinearColor(.012f,.023f,.025f,.89f), X,Y, 340*Scale, 93*Scale);
    const float Time = GetWorld()->GetTimeSeconds();
    auto Feedback = [&](const FString& Fallback)
    {
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || It->LocalDuration <= 0 || Time > It->LocalStart + It->LocalDuration + 2.f) continue;
            if (It->Slot < 2 && !Danger) continue;
            const float Progress = FMath::Clamp((Time-It->LocalStart)/It->LocalDuration,0.f,1.f);
            Line(2,FString::Printf(TEXT("%s   %d%%"), *It->Prompt(), FMath::FloorToInt(Progress*100)), Gold);
            HUD->DrawRect(Mint, X, Y+89*Scale, Progress*340*Scale, 4*Scale);
            return;
        }
        if (Time < NoticeUntil)
            Line(2,WorkNotice,bNoticeSuccess ? Mint : FLinearColor(1,.41f,.27f));
        else Line(2,Fallback,Mint);
    };
    auto Mark = [&](AGwangchonTask& Task, const TCHAR* Label)
    {
        FVector2D Screen;
        if (P->GetDistanceTo(&Task) > 1050 || !PC->ProjectWorldLocationToScreen(
            Task.GetActorLocation() + FVector(0,0,77), Screen) || Screen.Y < 32*Scale) return;
        if (Screen.X < X+380*Scale && Screen.Y > Y && Screen.Y < Y+122*Scale) return;
        const bool Reach = Task.CanOfferInteraction();
        const float Left = Screen.X - 36*Scale;
        HUD->DrawRect(FLinearColor(.01f,.024f,.022f,.85f),Left,Screen.Y-28*Scale,72*Scale,25*Scale);
        HUD->DrawText(Label, Reach ? Mint : Gold,Left+9*Scale, Screen.Y-25*Scale,GEngine->GetMediumFont(), Scale);
    };
    if (Bank)
    {
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || It->Slot != 2) continue;
            Line(0,TEXT("물가의 부들     채취  →  제작  →  전달"),Gold);
            const TCHAR* Steps[] = { TEXT("부들로 길가의 등불을 밝혀 보세요"), TEXT("부들 섬유 1개  →  등심지 1개"),
                TEXT("등심지 1개  ·  수레가 복구되면"), TEXT("길가의 등불을 밝혔습니다") };
            Line(1, Steps[FMath::Min(int32(It->Wick),3)], FLinearColor::White);
            if (It->Wick == 2) Feedback(TEXT("수레 앞짐 옆에서 심지 전달"));
            else if (It->Wick < 2)
            {
                Mark(**It,It->Wick ? TEXT("꼬기") : TEXT("부들"));
                Feedback(It->CanOfferInteraction() ? FString(TEXT("[G]  ")) + It->Prompt() : FString(TEXT("물가의 부들에 다가가세요")));
            }
            break;
        }
        return;
    }
    HUD->DrawRect(Done ? Mint : Gold, X,Y, 3*Scale, 93*Scale);
    Line(0,FString::Printf(TEXT("광촌의 밀가루 수레     %02d:%02d"), Seconds/60, Seconds%60), Done ? Mint : Gold);
    if (Danger)
    {
        const uint8 Roles = State.Actions.IsValidIndex(Helper) ? State.Actions[Helper] : 0;
        const TCHAR* RoleLabel = Roles & uint8(ECartHelp::Heal) ? TEXT("회복") :
            Roles & uint8(ECartHelp::Control) ? TEXT("제어") :
            Roles & uint8(ECartHelp::Cargo) ? TEXT("고정") :
            Roles & uint8(ECartHelp::Damage) ? TEXT("전투") : TEXT("");
        Line(1,FString::Printf(TEXT("남은 짐 %d    습격 %d / 2    적 %d    %s"),
            2-FMath::CountBits(uint32(State.Secured)), State.Wave, State.Threats, RoleLabel), FLinearColor::White);
        FString Hint = State.Secured == 3 ? TEXT("남은 수호자를 몰아내세요") :
            State.Secured == 0 ? TEXT("습격으로 풀린 앞뒤 포대를 묶으세요") :
            (State.Secured & 1) ? TEXT("수레 뒤쪽 포대를 묶으세요") : TEXT("수레 앞쪽 포대를 묶으세요");
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != PC || It->Slot >= 2 || !Available(**It)) continue;
            if (It->CanOfferInteraction()) Hint = FString(TEXT("[G]  ")) + It->Prompt() + TEXT("  ·  피격 시 중단");
            Mark(**It,It->Slot ? TEXT("뒷짐") : TEXT("앞짐"));
        }
        Feedback(Hint);
    }
    else if (Done)
    {

        FString Hint = State.bWickReturned ? TEXT("물가의 심지로 길가도 밝혔습니다") : TEXT("물가 샛길에서 등심지를 만들어 보세요");
        for (TActorIterator<AGwangchonTask> It(GetWorld()); It; ++It)
            if (It->GetOwner() == PC && It->Slot == 3 && It->Wick == 2)
            {
                Hint = It->CanOfferInteraction() ? TEXT("[G]  운송 등불에 심지 끼우기") : TEXT("수레 앞짐 옆에서 심지 전달");
                Mark(**It,TEXT("등불"));
            }
        Line(1, State.bRelieved ? FString(TEXT("다른 길의 동료가 짐을 지켰습니다")) :
            FString(Helped ? TEXT("참여 성공  ·  ") : TEXT("운송 재개  ·  ")) + FString::Join(State.Names,TEXT(" · ")).Left(19),Mint);
        Feedback(Hint);
    }
    else
    {
        Line(1,TEXT("운송 지연  ·  잠시 뒤 다시 도전하세요"), FLinearColor::White);
        Line(2,TEXT("교역소로 가는 길은 열려 있습니다"),Mint);
    }
}
