#include "CoastPassage.h"

#include "Components/BoxComponent.h"
#include "Components/BrushComponent.h"
#include "Components/CapsuleComponent.h"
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
    Sea->SetMobility(EComponentMobility::Static);
    Sea->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    GetBrushComponent()->SetupAttachment(Sea);
    GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    bWaterVolume = false;
    Priority = 5;
    FluidFriction = 0.45f;
}

void ACoastSeaVolume::PostInitializeComponents()
{
    // Old placed volumes may have serialized the former swimming flag.
    // Set this before the engine registers the physics volume.
    bWaterVolume = false;
    Super::PostInitializeComponents();
}

FVector ACoastSeaVolume::ConstrainWadingDelta(const UCharacterMovementComponent& Movement,
    const FVector& Start, const FVector& Delta)
{
    const ACharacter* Character = Movement.GetCharacterOwner();
    const UWorld* World = Movement.GetWorld();
    const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
    const double Distance = Delta.Size2D();
    if (!World || !Capsule || Distance <= UE_KINDA_SMALL_NUMBER || Movement.HasCustomGravity()
        || World->GetNonDefaultPhysicsVolumeCount() == 0)
    {
        return Delta;
    }

    double WaistHeight = Capsule->GetScaledCapsuleHalfHeight();
    if (Character->bIsCrouched)
    {
        const auto* DefaultCharacter = Character->GetClass()->GetDefaultObject<ACharacter>();
        if (DefaultCharacter && DefaultCharacter->GetCapsuleComponent())
        {
            WaistHeight = DefaultCharacter->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() * Capsule->GetShapeScale();
        }
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(CoastWadingFloor), false, Character);
    FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    // Another player is not dry ground; terrain, docks and the ferry deck are.
    Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);

    double AllowedFraction = 1.0;
    for (auto It = World->GetNonDefaultPhysicsVolumeIterator(); It; ++It)
    {
        const auto* Sea = Cast<ACoastSeaVolume>(It->Get());
        const auto* Box = Sea ? Cast<UBoxComponent>(Sea->GetRootComponent()) : nullptr;
        if (!Box)
        {
            continue;
        }
        const FBox Bounds = Box->Bounds.GetBox();
        const FVector End = Start + Delta * AllowedFraction;
        // Only the horizontal extent matters: jumping over deep water must not
        // bypass the boundary. No traces are issued in unrelated maps.
        if (FMath::Max(Start.X, End.X) < Bounds.Min.X || FMath::Min(Start.X, End.X) > Bounds.Max.X
            || FMath::Max(Start.Y, End.Y) < Bounds.Min.Y || FMath::Min(Start.Y, End.Y) > Bounds.Max.Y)
        {
            continue;
        }

        constexpr double NoSupportDepth = TNumericLimits<double>::Max();
        const auto DepthAt = [&](const FVector& Position)
        {
            if (Position.X < Bounds.Min.X || Position.X > Bounds.Max.X
                || Position.Y < Bounds.Min.Y || Position.Y > Bounds.Max.Y)
            {
                return 0.0;
            }
            // Trace down from the candidate capsule, not the water surface:
            // a solid deck/bridge is valid support, but an overhead deck isn't.
            const double Top = Position.Z + Movement.MaxStepHeight + 2.0;
            const double Bottom = Bounds.Min.Z - 1.0;
            FHitResult Floor;
            if (Top <= Bottom || !World->LineTraceSingleByChannel(Floor,
                FVector(Position.X, Position.Y, Top), FVector(Position.X, Position.Y, Bottom),
                Capsule->GetCollisionObjectType(), Query, Response))
            {
                return NoSupportDepth;
            }
            return FMath::Max(0.0, Bounds.Max.Z - Floor.ImpactPoint.Z);
        };

        // An invalid starting position (e.g. an explicit spawn below the limit)
        // may recover along equal or decreasing supported depth, never deeper.
        const auto CanEnter = [&](double PreviousDepth, double NextDepth)
        {
            return NextDepth <= WaistHeight
                || (PreviousDepth > WaistHeight && PreviousDepth < NoSupportDepth && NextDepth <= PreviousDepth);
        };

        // Check the whole swept horizontal path, including fast/dash movement.
        // Capping work conservatively also caps the admitted distance.
        const double Step = FMath::Clamp(Capsule->GetScaledCapsuleRadius() * 0.5, 5.0, 25.0);
        const double CheckedFraction = FMath::Min(AllowedFraction, 512.0 * Step / Distance);
        const int32 Samples = FMath::Max(1, FMath::CeilToInt(CheckedFraction * Distance / Step));
        double Last = 0.0;
        double LastDepth = DepthAt(Start);
        for (int32 Index = 1; Index <= Samples; ++Index)
        {
            const double Next = CheckedFraction * Index / Samples;
            const double Depth = DepthAt(Start + Delta * Next);
            if (!CanEnter(LastDepth, Depth))
            {
                // Close to the waist-depth contour rather than stopping a whole
                // sample early. Ordinary capsule collision still resolves rocks.
                double Low = Last;
                double High = Next;
                for (int32 Trial = 0; Trial < 8; ++Trial)
                {
                    const double Mid = (Low + High) * 0.5;
                    if (CanEnter(LastDepth, DepthAt(Start + Delta * Mid)))
                    {
                        Low = Mid;
                    }
                    else
                    {
                        High = Mid;
                    }
                }
                Last = Low;
                break;
            }
            Last = Next;
            LastDepth = Depth;
        }
        AllowedFraction = Last;
        if (AllowedFraction <= UE_KINDA_SMALL_NUMBER)
        {
            AllowedFraction = 0.0;
            break;
        }
    }

    // Gravity/jump remains normal while horizontal travel is restricted.
    FVector AllowedDelta = Delta * AllowedFraction;
    if (Movement.IsFalling())
    {
        AllowedDelta.Z = Delta.Z;
    }
    return AllowedDelta;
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
