#include "GwangchonCart.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Components/SphereComponent.h"
#include "Component/Combat/PawnCombatComponent.h"
#include "Item/Weapon/RPGWeaponBase.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "RPGGameplayTags.h"
#include "Town/RPGTownCharacterComponent.h"
#include "Component/UI/RPGInteractionProgressComponent.h"
#include "Riding/RPGRidingTimedInteractionLease.h"
#include "Riding/RPGRidingComponent.h"
#include "Combat/RPGCombatControlTypes.h"

namespace
{
    constexpr float WorkSeconds = 2.f;
    const FVector Wagon(57200, 825, 140);
    const FVector Ledger(662, 490, 115);
    const FVector Sites[] = { FVector(57020, 506, 140), FVector(57400, 554, 140),
        FVector(54615, -1820, 320), FVector(57020, 506, 140), Ledger };

    bool Living(ARPGPlayer* P)
    {
        if (!IsValid(P) || !P->IsPlayerControlled() || !P->GetPlayerState() ||
            !P->GetController() || P->GetController()->GetPawn() != P) return false;
        auto* ASC = P->GetAbilitySystemComponent();
        const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
        return Stats && ASC->GetAvatarActor() == P && Stats->GetCurrentHealth() > 0 &&
            !ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death);
    }
}

void UGwangchonField::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (World.GetNetMode() != NM_Client && UGameplayStatics::GetCurrentLevelName(&World) == TEXT("L_PortalField"))
        World.SpawnActor<AGwangchonCart>(Wagon, FRotator::ZeroRotator);
    if (World.GetNetMode() != NM_Client && UGameplayStatics::GetCurrentLevelName(&World) == TEXT("L_Town"))
        World.SpawnActor<AGwangchonCart>(Ledger, FRotator::ZeroRotator);
}

AGwangchonTask::AGwangchonTask()
{
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    auto* Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Reach"));
    SetRootComponent(Sphere);
    Sphere->InitSphereRadius(123);
    Sphere->SetCanEverAffectNavigation(false);
    Sphere->SetCollisionObjectType(ECC_WorldDynamic);
    Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
    Sphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    InteractableData.InteractableType = EInteractableType::Device;
    InteractableData.InteractionDuration = 0;
    InteractableData.Action = FText::FromString(TEXT("밀가루 포대 묶기"));
}

void AGwangchonTask::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Cart);
    DOREPLIFETIME(ThisClass, Key);
    DOREPLIFETIME(ThisClass, Slot);
    DOREPLIFETIME(ThisClass, Wick);
    DOREPLIFETIME(ThisClass, Attempt);
    DOREPLIFETIME(ThisClass, Invite);
}

bool AGwangchonTask::CanOfferInteraction() const
{
    auto* PC = Cast<APlayerController>(GetOwner());
    return IsValid(Cart) && Cart->Available(*this) && PC && PC->GetPawn() &&
        FVector::DistSquared(PC->GetPawn()->GetActorLocation(), GetActorLocation()) <= FMath::Square(165.);
}

bool AGwangchonTask::CanApproveRidingTimedInteraction(APlayerController* PC) const
{
    if (!PC || PC != GetOwner() || !CanOfferInteraction() || bInterrupted) return false;
    auto* P = Cast<ARPGPlayer>(PC->GetPawn());
    if (!HasAuthority()) return true;
    if (!Living(P) || P->GetCharacterMovement()->MovementMode == MOVE_None) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CartReach), false, P);
    Query.AddIgnoredActor(this);
    return !GetWorld()->LineTraceTestByChannel(P->GetPawnViewLocation(), GetActorLocation(), ECC_WorldStatic, Query);
}

// Region and standalone avatars need not have an authenticated mount session.
// A tap requests a server clock. A second tap never advances or restarts it.
void AGwangchonTask::Interact(APlayerController* PC)
{
    if (PC && PC == GetOwner() && CanOfferInteraction()) ServerWork(PC->GetPawn(), Key);
}

void AGwangchonTask::ServerWork_Implementation(APawn* Pawn, FGuid Expected)
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (bWorking || !PC || !IsValid(Pawn) || PC->GetPawn() != Pawn || !Key.IsValid() || Key != Expected ||
        !CanApproveRidingTimedInteraction(PC) || RPGCombatControl::IsActionBlocked(Pawn)) return;
    const auto* Riding = Pawn->FindComponentByClass<URPGRidingComponent>();
    if (!Riding || Riding->GetRidingState().Mode != ERPGRidingMode::OnFoot ||
        FRPGRidingTimedInteractionLease::HasPending(Pawn)) return;
    if (Slot == 4)
    {
        ClientWork(Pawn, ECartWork::Completed);
        return;
    }
    FootRevision = Riding->GetRidingState().Key.StateRevision;
    bWorking = true;
    Worker = Pawn;
    FinishAt = GetWorld()->GetTimeSeconds() + WorkSeconds;
    if (Slot < 2) Cart->StartWork();
    ClientWork(Pawn, ECartWork::Started);
}

void AGwangchonTask::UpdateWork()
{
    if (!bWorking) return;
    auto* PC = Cast<APlayerController>(GetOwner());
    auto* P = Worker.Get();
    const auto* R = P ? P->FindComponentByClass<URPGRidingComponent>() : nullptr;
    const bool Valid = PC && P && PC->GetPawn() == P && R && R->GetRidingState().Mode == ERPGRidingMode::OnFoot &&
        R->GetRidingState().Key.StateRevision == FootRevision && !FRPGRidingTimedInteractionLease::HasPending(P) &&
        CanApproveRidingTimedInteraction(PC) && !RPGCombatControl::IsActionBlocked(P);
    if (Valid && GetWorld()->GetTimeSeconds() < FinishAt) return;
    const bool Hit = bInterrupted;
    bWorking = bInterrupted = false;
    Worker.Reset();
    if (PC) ClientWork(P, Valid ? ECartWork::Completed : Hit ? ECartWork::Hit : ECartWork::Interrupted);
    if (Valid) Cart->FinishWork(*this);
    else UE_LOG(LogTemp, Display, TEXT("Freight cancelled slot=%d"), Slot);
}

void AGwangchonTask::ClientWork_Implementation(APawn* P, ECartWork Result)
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !P || PC->GetPawn() != P) return;
    if (Slot == 4)
    {
        if (IsValid(Cart)) Cart->TurnPage();
        return;
    }
    const bool Completed = Result == ECartWork::Completed;
    const bool Relieved = Result == ECartWork::Relieved;
    const float Seconds = Result == ECartWork::Started ? WorkSeconds : 0.f;
    LocalStart = GetWorld()->GetTimeSeconds();
    LocalDuration = Seconds;
    if (Seconds > 0) WorkingLabel = Prompt();
    if (IsValid(Cart))
    {
        Cart->NoticeUntil = Seconds > 0 ? 0 : LocalStart + 1.65f;
        Cart->bNoticeSuccess = Completed || Relieved;
        Cart->WorkNotice = Completed ? WorkingLabel + TEXT(" 완료") :
            Relieved ? TEXT("밧줄을 놓아도 됩니다  ·  운송 재개") :
            Result == ECartWork::Hit ? TEXT("피격으로 중단  ·  수호자를 떼어 내세요") : TEXT("작업 중단  ·  다시 시도하세요");
    }
    auto* Progress = PC->FindComponentByClass<URPGInteractionProgressComponent>();
    if (!Progress) return;
    if (Seconds > 0) Progress->BeginInteraction(P, this, FText::FromString(Prompt()), Seconds);
    else Progress->EndInteraction(Completed ? ERPGActionProgressEndReason::Completed : ERPGActionProgressEndReason::Cancelled);
}

FString AGwangchonTask::Prompt() const
{
    if (Slot == 4) return TEXT("운송 장부 펼치기");
    if (Slot == 3) return TEXT("등불에 심지 끼우기");
    if (Slot == 2) return Wick == 0 ? TEXT("부들 섬유 채취") : TEXT("섬유 한 올로 등심지 꼬기");
    return Slot == 0 ? TEXT("앞짐 고정") : TEXT("뒷짐 고정");
}

AGwangchonCart::AGwangchonCart()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(5);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = .1f;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Clearing")));
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Signal"));
    Lamp->SetupAttachment(GetRootComponent());
    Lamp->SetRelativeLocation(FVector(-189,-174,55));
    Lamp->SetLightColor(FLinearColor(1,.46f,.11f));
    Lamp->SetCastShadows(false);
    Lamp->SetAttenuationRadius(610.f);
    Lamp->SetIntensity(0);
}

void AGwangchonCart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, State);
}

float AGwangchonCart::Now() const
{
    auto* GS = GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void AGwangchonCart::BeginPlay()
{
    Super::BeginPlay();
    bTown = UGameplayStatics::GetCurrentLevelName(this) == TEXT("L_Town");
    if (HasAuthority())
    {
        bManaged = GetNetMode() == NM_DedicatedServer && FParse::Param(FCommandLine::Get(), TEXT("RPGManagedTown"));
        if (bManaged)
        {
            Directory = FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_RPG_TOWN_DIRECTORY"));
            State.bAwaiting = true;
        }
        State.Until = Now() + 300;
#if !UE_BUILD_SHIPPING
        if (FParse::Param(FCommandLine::Get(), TEXT("CartDemo"))) State.Until = Now();
#endif
        if (!bTown) Creature = LoadClass<ARPGNonPlayerCharacter>(nullptr,
            TEXT("/Game/Blueprints/Character/NPC/Gruntling/Guardian/BP_Gruntling_Guardian.BP_Gruntling_Guardian_C"));
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        SetActorTickInterval(0.f);
        if (!bTown) DressBank();
        AHUD::OnHUDPostRender.AddUObject(this, &ThisClass::Draw);
    }
}

void AGwangchonCart::EndPlay(EEndPlayReason::Type Reason)
{
    AHUD::OnHUDPostRender.RemoveAll(this);
    RestoreWagon();
    if (HasAuthority() && !GetWorld()->bIsTearingDown) Cleanup();
    Super::EndPlay(Reason);
}

void AGwangchonCart::Cleanup(ECartPhase NextPhase)
{
    // The controller retains focus between taps. Keep its targets alive for
    // this connection and invalidate their attempt tokens instead of dangling focus.
    for (auto& T : Tasks) if (T.IsValid())
    {
        // Bank work is personal and remains valid until the round resets.
        if (T->Slot == 2 && NextPhase != ECartPhase::Normal) continue;
        if (T->bWorking)
            T->ClientWork(T->Worker.Get(), T->Slot < 2 && NextPhase == ECartPhase::Restored ?
                ECartWork::Relieved : ECartWork::Interrupted);
        T->ResetInvite();
        T->Worker.Reset();
        T->bWorking = T->bInterrupted = false;
        T->Key = FGuid::NewGuid();
        T->ForceNetUpdate();
    }
    for (auto& N : Pack) if (N.IsValid())
    {
        N->RetireEncounterSummon();
        if (auto* Combat = N->GetPawnCombatComponent())
            for (auto* Weapon : Combat->GetRegisteredStartupWeapons())
                if (IsValid(Weapon)) Weapon->Destroy();
        N->Destroy();
    }
    Pack.Reset();
    Ready.Reset();
    State.Threats = 0;
}

void AGwangchonCart::SetPhase(ECartPhase Phase, float At)
{
    const ECartPhase Previous = State.Phase;
    Cleanup(Phase);
    State.Phase = Phase;
    if (Phase != ECartPhase::Restored)
    {
        State.bRelieved = false;
        State.Secured = State.Wave = 0;
        State.Helpers.Reset();
        State.Names.Reset();
        State.Actions.Reset();
    }
    switch (Phase)
    {
    case ECartPhase::Normal:
        State.Until = At + 300;
        State.bWickReturned = false;
        for (auto& Task : Tasks) if (Task.IsValid()) Task->Wick = 0;
        break;
    case ECartPhase::Danger:
        if (Previous != ECartPhase::Delayed) HardStop = At + 600;
        State.Until = FMath::Min(At + 180, HardStop);
        ++State.Attempt;
        for (auto& Task : Tasks) if (Task.IsValid())
        {
            if (Task->Slot >= 2) continue;
            Task->Key = FGuid::NewGuid();
            Task->Attempt = State.Attempt;
            Task->ForceNetUpdate();
        }
        bLocalClock = false;
        if (!bTown) SpawnWave();
        break;
    case ECartPhase::Delayed: State.Until = FMath::Min(At + 60, HardStop); break;
    case ECartPhase::Restored:
        State.Until = At + 900;
        if (GetNetMode() == NM_DedicatedServer && State.Helpers.Num() > 1)
        {
            for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
            {
                auto* PC = It->Get();
                auto* PS = PC ? PC->GetPlayerState<APlayerState>() : nullptr;
                if (PS && State.Helpers.Contains(PS->GetPlayerId())) OfferTask(PC, 0);
            }
            for (auto& T : Tasks) if (T.IsValid() && HelperId(*T) != INDEX_NONE)
                T->SetPeer(ECartPair::Free, INDEX_NONE);
        }
        break;
    }
    UE_LOG(LogTemp, Display, TEXT("Freight phase=%d attempt=%d until=%.1f participants=%d"), int(Phase), State.Attempt, State.Until, State.Helpers.Num());
    ForceNetUpdate();
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs PreviewFreight(
    TEXT("rpg.Freight"), TEXT("Field authority only: reset, arm, start, skip"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->GetNetMode() == NM_Client || Args.Num() != 1) return;
        for (TActorIterator<AGwangchonCart> It(World); It; ++It) It->Preview(Args[0]);
    }));

void AGwangchonCart::Preview(FString Command)
{
    if (!HasAuthority() || bManaged || bTown) return;
    if (Command == TEXT("reset") || Command == TEXT("arm")) SetPhase(ECartPhase::Normal, Now());
    if (Command == TEXT("start")) SetPhase(ECartPhase::Danger, Now());
    if (Command == TEXT("arm") || Command == TEXT("skip")) State.Until = Now();
    ForceNetUpdate();
}
#endif

void AGwangchonCart::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority() && GetWorld()->GetTimeSeconds() >= NextAuthorityUpdate)
    {
        const float Time = Now();
        if (GetNetMode() != NM_DedicatedServer) NextAuthorityUpdate = GetWorld()->GetTimeSeconds() + .1f;

        if (bManaged) SyncRoad();
        if (!bManaged && (State.Phase == ECartPhase::Danger || State.Phase == ECartPhase::Delayed) && Time >= HardStop)
            SetPhase(ECartPhase::Normal, HardStop);
        if (!bManaged && Time >= State.Until)
        {
            switch (State.Phase)
            {
            case ECartPhase::Danger: SetPhase(ECartPhase::Delayed, State.Until); break;
            case ECartPhase::Delayed: SetPhase(ECartPhase::Danger, State.Until); break;
            case ECartPhase::Restored: SetPhase(ECartPhase::Normal, State.Until); break;
            default: break;
            }
        }
        UpdatePlayers();
        if (State.Phase == ECartPhase::Restored) UpdateInvites();
        for (auto& Task : Tasks) if (Task.IsValid()) Task->UpdateWork();
        if (!bTown && State.Phase == ECartPhase::Danger && Time < State.Until) UpdatePack();
    }
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (bTown) PresentTown();
        else Present();
    }
}

bool AGwangchonCart::Available(const AGwangchonTask& Task) const
{
    if (bTown) return Task.Slot == 4;
    if (State.bAwaiting && Task.Slot != 2) return false;
    if (Task.Slot == 2) return Task.Wick < 2;
    if (Task.Slot == 3) return State.Phase == ECartPhase::Restored && Task.Wick == 2 && Now() < State.Until;
    return State.Phase == ECartPhase::Danger && State.Attempt == Task.Attempt &&
        Task.Slot < 2 && !(State.Secured & (1 << Task.Slot)) && (!HasAuthority() || Now() < State.Until);
}

bool AGwangchonCart::CanShareMercy(ARPGPlayer& Caster, ARPGPlayer& Ally, const AActor* Hit)
{
    if (!Hit || Caster.GetNetMode() != NM_DedicatedServer || &Caster == &Ally ||
        !Living(&Caster) || !Living(&Ally)) return false;

    // Channel seats do not confer dungeon membership. Keep the exception local
    // to the active fight, after the skill's normal checks for allies and cover.
    for (ARPGPlayer* Player : { &Caster, &Ally })
    {
        auto* PC = Cast<APlayerController>(Player->GetController());
        if (!PC || !PC->GetNetConnection() || !PC->FindComponentByClass<URPGTownCharacterComponent>()) return false;
    }
    for (TActorIterator<AGwangchonCart> It(Caster.GetWorld()); It; ++It)
    {
        if (It->State.Phase != ECartPhase::Danger || It->Now() >= It->State.Until ||
            Caster.GetDistanceTo(*It) > 2100 || Ally.GetDistanceTo(*It) > 2100) continue;
        for (const auto& NPC : It->Pack)
            if (NPC.Get() == Hit) return true;
    }
    return false;
}

void AGwangchonCart::StartWork()
{
    if (bLocalClock) return;
    bLocalClock = true;
    if (bManaged) RequestRoad(TEXT("rope"));
    State.Until = FMath::Min(Now() + 90, State.Until);
    ForceNetUpdate();
}

void AGwangchonCart::FinishWork(AGwangchonTask& Task)
{
    if (!HasAuthority() || !Available(Task)) return;
    if (Task.Slot >= 2)
    {
        const uint8 Next = Task.Wick + 1;
        if (Next == 3 && !State.bWickReturned)
        {
            if (bManaged) RequestRoad(TEXT("reply"));
            else State.bWickReturned = true;
        }
        for (auto& Site : Tasks) if (Site.IsValid() && Site->GetOwner() == Task.GetOwner())
        {
            Site->Wick = Next;
            Site->Key = FGuid::NewGuid();
            Site->ForceNetUpdate();
        }
        UE_LOG(LogTemp, Display, TEXT("Freight wick=%d"), Next);
        ForceNetUpdate();
        return;
    }
    State.Secured |= 1 << Task.Slot;
    Help(Cast<APlayerController>(Task.GetOwner())->GetPawn<ARPGPlayer>(), ECartHelp::Cargo);
    UE_LOG(LogTemp, Display, TEXT("Freight lash=%d mask=%d"), Task.Slot, State.Secured);
    if (State.Wave == 1) SpawnWave();
    ForceNetUpdate();
}

void AGwangchonCart::Help(ARPGPlayer* P, ECartHelp Contribution)
{
    if (!HasAuthority() || State.Phase != ECartPhase::Danger || Now() >= State.Until || !Living(P) ||
        FVector::DistSquared(P->GetActorLocation(), Wagon) > FMath::Square(2650.)) return;
    APlayerState* PS = P->GetPlayerState();
    const int32 Id = PS->GetPlayerId();
    int32 Index = State.Helpers.IndexOfByKey(Id);
    if (Index == INDEX_NONE)
    {
        Index = State.Helpers.Add(Id);
        State.Names.Add(GetNetMode() == NM_Standalone ? FString(TEXT("나")) : PS->GetPlayerName().Left(16));
        State.Actions.Add(0);
    }
    uint8& Roles = State.Actions[Index];
    if (Roles & uint8(Contribution)) return;
    Roles |= uint8(Contribution);
    const TCHAR* Label = Contribution == ECartHelp::Damage ? TEXT("damage") : Contribution == ECartHelp::Control ?
        TEXT("control") : Contribution == ECartHelp::Heal ? TEXT("heal") : TEXT("lash");
    UE_LOG(LogTemp, Display, TEXT("Freight helper=%d action=%s roles=%d"), Id, Label, int(Roles));
    ForceNetUpdate();
}

void AGwangchonCart::UpdatePlayers()
{
    Tasks.RemoveAll([](auto& T)
    {
        if (T.IsValid() && !IsValid(T->GetOwner())) T->Destroy();
        return !T.IsValid();
    });
    for (auto It = Observed.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
    for (auto It = Fallen.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* PC = It->Get();
        auto* P = PC ? Cast<ARPGPlayer>(PC->GetPawn()) : nullptr;
        if (!IsValid(P) || !P->GetAbilitySystemComponent()) continue;
        if (bTown)
        {
            if (P->GetDistanceTo(this) < 800) OfferTask(PC, 4);
            continue;
        }
        const double Distance = FVector::Dist2D(P->GetActorLocation(), Wagon);
        if (!Living(P))
        {
            auto* ASC = P->GetAbilitySystemComponent();
            if (!Observed.Contains(P) || Distance > 2700 ||
                !ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)) continue;
            const float DiedAt = Fallen.FindOrAdd(P, Now());
            if (Now() < DiedAt + 5) continue;
            const auto* Stats = ASC->GetSet<URPGAttributeSet>();
            if (Stats && Stats->GetMaxHealth() > 0 && P->TeleportTo(FVector(51700,0,180), FRotator::ZeroRotator))
            {
                ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), Stats->GetMaxHealth());
                ASC->RemoveLooseGameplayTag(RPGGameplayTags::Shared_Status_Death);
                if (P->RestoreEncounterPresentation()) P->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                Fallen.Remove(P);
            }
            continue;
        }
        Fallen.Remove(P);
        if (FVector::Dist2D(P->GetActorLocation(), Sites[2]) < 850)
        {
            OfferTask(PC, 2);
            OfferTask(PC, 3);
            if (!Observed.Contains(P)) Observe(*P);
        }
        if (Distance > 2600) continue;
        if (State.Phase == ECartPhase::Normal && !State.bAwaiting && Now() >= State.Until && Distance <= 1960)
        {
            if (bManaged) RequestRoad(TEXT("approach"));
            else SetPhase(ECartPhase::Danger, Now());
        }
        if (State.Phase != ECartPhase::Danger) continue;
        if (!Observed.Contains(P)) Observe(*P);
        for (uint8 Slot = 0; Slot < 2; ++Slot)
            if (!(State.Secured & (1 << Slot))) OfferTask(PC, Slot);
    }
}

void AGwangchonCart::OfferTask(APlayerController* PC, uint8 Slot)
{
    if (Tasks.ContainsByPredicate([&](const auto& T){ return T.IsValid() && T->GetOwner() == PC && T->Slot == Slot; })) return;
    FActorSpawnParameters Params;
    Params.Owner = PC;
    auto* Task = GetWorld()->SpawnActor<AGwangchonTask>(Sites[Slot], FRotator::ZeroRotator, Params);
    if (!Task) return;
    Task->Slot = Slot;
    if (Slot == 4) Task->InteractableData.Action = FText::FromString(Task->Prompt());
    Task->Cart = this;
    Task->Key = FGuid::NewGuid();
    Task->Attempt = State.Attempt;
    Tasks.Add(Task);
}
