#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeepPool.generated.h"

class ACharacter;
class UPhysicalMaterial;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class USoundBase;
class USoundAttenuation;
class UStaticMeshComponent;

/** Cosmetic shallow water. Place the origin at the waterline and rotate around Z. Dimensions are in cm. */
UCLASS()
class RPGMINEWATER_API ASeepPool : public AActor
{
    GENERATED_BODY()

public:
    ASeepPool();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    /** Surface film on the walkable floor at a foot contact, if any. Pools have no gameplay collision. */
    static UPhysicalMaterial* FindGroundCover(UWorld& World, const FVector& GroundPoint);

    UPROPERTY(EditAnywhere, Category="Pool", meta=(ClampMin="10"))
    FVector2D SurfaceSize = FVector2D(420, 165);

    UPROPERTY(EditAnywhere, Category="Pool")
    TObjectPtr<UMaterialInterface> SurfaceMaterial;

    UPROPERTY(EditAnywhere, Category="Seep")
    TObjectPtr<UMaterialInterface> DropletMaterial;

    /** Local vector to the crack above this pool. Use zero height for still water. */
    UPROPERTY(EditAnywhere, Category="Seep")
    FVector DripSource = FVector(0, 0, 280);

    UPROPERTY(EditAnywhere, Category="Seep", meta=(ClampMin="0.15"))
    FVector2D DripInterval = FVector2D(0.9, 3.3);

    UPROPERTY(EditAnywhere, Category="Seep", meta=(ClampMin="0", ClampMax="3"))
    float RippleStrength = 1.f;

    UPROPERTY(EditAnywhere, Category="Seep")
    TObjectPtr<UNiagaraSystem> SplashEffect;

    UPROPERTY(EditAnywhere, Category="Seep")
    TObjectPtr<USoundBase> DripSound;

    /** Spatial splash played once when a falling character lands in this pool. */
    UPROPERTY(EditAnywhere, Category="Pool")
    TObjectPtr<USoundBase> LandingSound;

    UPROPERTY(EditAnywhere, Category="Seep")
    TObjectPtr<USoundAttenuation> Attenuation;

private:
    UPROPERTY(VisibleAnywhere, Category="Pool")
    TObjectPtr<UStaticMeshComponent> Surface;

    UPROPERTY(VisibleAnywhere, Category="Pool")
    TObjectPtr<UStaticMeshComponent> Drop;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Water;

    void Impact(const FVector& Location, float WaveStrength, float SplashScale);
    void CheckFeet();
    void ResetDrop();
    bool IsNearListener() const;
    bool IsInsideWetFootprint(const FVector& LocalPoint) const;
    bool CoversFloor(const FVector& LocalPoint) const;

    struct FContactState
    {
        uint8 PlantedFeet = 0;
        float FallSpeed = 0.f;
    };
    TMap<TWeakObjectPtr<ACharacter>, FContactState> Contacts;
    FVector DropOrigin;
    float FallClock = 0;
    float FormationDuration = 0;
    float FootClock = 0;
    int32 RingIndex = 0;
    bool bNearby = false;
};
