#include "CoastPassage.h"

#include "Components/BoxComponent.h"
#include "Components/BrushComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

ACoastSeaVolume::ACoastSeaVolume()
{
    auto* Sea = CreateDefaultSubobject<UBoxComponent>(TEXT("SeaBounds"));
    SetRootComponent(Sea);
    Sea->InitBoxExtent(FVector(50000, 50000, 1500));
    Sea->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    GetBrushComponent()->SetupAttachment(Sea);
    GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    bWaterVolume = true;
    Priority = 5;
    FluidFriction = 0.45f;
}

void ACoastSeaVolume::ActorEnteredVolume(AActor* Other)
{
    Super::ActorEnteredVolume(Other);
    ACharacter* Character = Cast<ACharacter>(Other);
    if (!Character || PriorSettings.Contains(Character))
    {
        return;
    }

    UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
    auto& Agent = Movement->GetNavAgentPropertiesRef();
    PriorSettings.Add(Character, {bool(Agent.bCanSwim), Movement->Buoyancy});
    Agent.bCanSwim = true;
    Movement->Buoyancy = 1.08f;
    if (Character->GetLocalRole() != ROLE_SimulatedProxy)
    {
        Movement->SetMovementMode(MOVE_Swimming);
    }
}

void ACoastSeaVolume::ActorLeavingVolume(AActor* Other)
{
    Super::ActorLeavingVolume(Other);
    ACharacter* Character = Cast<ACharacter>(Other);
    FSwimSettings Prior;
    if (Character && PriorSettings.RemoveAndCopyValue(Character, Prior))
    {
        auto* Movement = Character->GetCharacterMovement();
        Movement->GetNavAgentPropertiesRef().bCanSwim = Prior.bCanSwim;
        Movement->Buoyancy = Prior.Buoyancy;
    }
}

void ACoastSeaVolume::EndPlay(const EEndPlayReason::Type Reason)
{
    TArray<TWeakObjectPtr<ACharacter>> Characters;
    PriorSettings.GetKeys(Characters);
    for (const auto& Character : Characters)
    {
        if (Character.IsValid())
        {
            ActorLeavingVolume(Character.Get());
        }
    }
    Super::EndPlay(Reason);
}

ACoastPassageBoat::ACoastPassageBoat()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
    SetRootComponent(Hull);
    Hull->SetMobility(EComponentMobility::Movable);
    Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Hull->CanCharacterStepUpOn = ECB_Yes;
}

bool ACoastPassageBoat::HasHelmCrew(bool bGoingToIsland) const
{
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* Controller = It->Get();
        ACharacter* Character = Controller ? Controller->GetCharacter() : nullptr;
        if (Character && Character->GetMovementBase() == Hull)
        {
            const float AlongDeck = GetActorTransform().InverseTransformPosition(Character->GetActorLocation()).X;
            if ((bGoingToIsland ? AlongDeck : -AlongDeck) > 230.f)
            {
                return true;
            }
        }
    }
    return false;
}

void ACoastPassageBoat::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameState();
    if (!State)
    {
        return;
    }

    const double Now = State->GetServerWorldTimeSeconds();
    const bool bHeadingOut = SignedDepartureTime > 0;
    const double Progress = SignedDepartureTime == 0 ? 1.0 :
        FMath::Clamp((Now - FMath::Abs(SignedDepartureTime)) / FMath::Max(1.f, CrossingSeconds), 0.0, 1.0);
    const double Eased = FMath::SmoothStep(0.0, 1.0, Progress);
    FVector Position = FMath::Lerp(Harbor, Island, bHeadingOut ? Eased : 1.0 - Eased);
    Position.Z += 5.f * FMath::Sin(Now * 1.4) * FMath::Sin(PI * Progress);
    SetActorLocation(Position);

    if (HasAuthority() && Progress >= 1.0 && HasHelmCrew(!bHeadingOut))
    {
        SignedDepartureTime = (bHeadingOut ? -1.0 : 1.0) * FMath::Max(Now, UE_DOUBLE_SMALL_NUMBER);
        ForceNetUpdate();
    }
}

void ACoastPassageBoat::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACoastPassageBoat, SignedDepartureTime);
}
