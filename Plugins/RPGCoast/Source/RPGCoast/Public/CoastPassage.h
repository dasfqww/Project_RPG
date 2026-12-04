#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PhysicsVolume.h"
#include "CoastPassage.generated.h"

class UCharacterMovementComponent;
class UStaticMeshComponent;

UCLASS()
class RPGCOAST_API ACoastSeaVolume : public APhysicsVolume
{
    GENERATED_BODY()

public:
    ACoastSeaVolume();
    virtual void PostInitializeComponents() override;

    // The volume's top is the still-water surface. The standing capsule's
    // half-height approximates the player's waist above the supporting floor.
    // Use on the authority and autonomous prediction before swept translation.
    static FVector ConstrainWadingDelta(const UCharacterMovementComponent& Movement,
        const FVector& Start, const FVector& Delta);
};

UCLASS()
class RPGCOAST_API ACoastPassageBoat : public AActor
{
    GENERATED_BODY()

public:
    ACoastPassageBoat();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boat")
    TObjectPtr<UStaticMeshComponent> Hull;

    // The placed hull's origin and the opposite berth, both in world space.
    UPROPERTY(EditInstanceOnly, Category="Boat")
    FVector Harbor = FVector::ZeroVector;

    UPROPERTY(EditInstanceOnly, Category="Boat")
    FVector Island = FVector(6000, 0, 0);

    UPROPERTY(EditAnywhere, Category="Boat", meta=(ClampMin="1"))
    float CrossingSeconds = 24.f;

private:
    // Sign encodes the destination. Zero means the boat has never left harbor.
    UPROPERTY(Replicated)
    double SignedDepartureTime = 0.0;

    bool HasHelmCrew(bool bGoingToIsland) const;
};
