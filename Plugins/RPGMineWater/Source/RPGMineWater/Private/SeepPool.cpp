#include "SeepPool.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ASeepPool::ASeepPool()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bAllowTickOnDedicatedServer = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetReplicates(false);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Waterline")));
    Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
    Drop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Droplet"));
    for (auto* Mesh : { Surface.Get(), Drop.Get() })
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
    }
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Surface->SetStaticMesh(Plane.Object);
    Drop->SetStaticMesh(Sphere.Object);
    Drop->SetVisibility(false);
}

void ASeepPool::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Surface->SetRelativeScale3D(FVector(SurfaceSize.X / 100., SurfaceSize.Y / 100., 1));
    Surface->SetMaterial(0, SurfaceMaterial);
    Drop->SetMaterial(0, DropletMaterial);
    Drop->SetRelativeLocation(DripSource);
}

void ASeepPool::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer) return;
    Water = Surface->CreateDynamicMaterialInstance(0);
    ResetDrop();
    SetActorTickInterval(0.24f);
}

bool ASeepPool::IsNearListener() const
{
    const float Reach = 2400.f + 0.5f * FMath::Max(SurfaceSize.X, SurfaceSize.Y);
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const APlayerController* PC = It->Get();
        if (PC && PC->IsLocalController() && PC->PlayerCameraManager &&
            FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) < FMath::Square(Reach))
            return true;
    }
    return false;
}

void ASeepPool::ResetDrop()
{
    const float MinDelay = FMath::Max(0.15f, static_cast<float>(DripInterval.X));
    FallClock = -FMath::FRandRange(MinDelay, FMath::Max(MinDelay, static_cast<float>(DripInterval.Y)));
    FormationDuration = FMath::Min(-FallClock, 0.9f);
    DropOrigin = DripSource + FVector(FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(-1.5f, 1.5f), 0);
    Drop->SetVisibility(false);
}

void ASeepPool::Impact(const FVector& Location, float WaveStrength, float SplashScale)
{
    static const FName Rings[] = { TEXT("Impact0"), TEXT("Impact1"), TEXT("Impact2"), TEXT("Impact3") };
    if (Water)
        Water->SetVectorParameterValue(Rings[RingIndex++ % UE_ARRAY_COUNT(Rings)],
            FLinearColor(Location.X, Location.Y, GetWorld()->GetTimeSeconds(), RippleStrength * WaveStrength));
    if (SplashEffect)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SplashEffect, Location, FRotator::ZeroRotator,
            FVector(SplashScale), true, true, ENCPoolMethod::AutoRelease);
}

bool ASeepPool::IsInsideWetFootprint(const FVector& LocalPoint) const
{
    if (SurfaceSize.X <= 0 || SurfaceSize.Y <= 0) return false;
    const FVector2D UV(2. * LocalPoint.X / SurfaceSize.X, 2. * LocalPoint.Y / SurfaceSize.Y);
    return UV.SizeSquared() <= 0.78;
}

bool ASeepPool::CoversFloor(const FVector& LocalPoint) const
{
    return LocalPoint.Z >= -12. && LocalPoint.Z <= 0.5 && IsInsideWetFootprint(LocalPoint);
}

UPhysicalMaterial* ASeepPool::FindGroundCover(UWorld& World, const FVector& GroundPoint)
{
    for (TActorIterator<ASeepPool> It(&World); It; ++It)
    {
        const ASeepPool& Pool = **It;
        const FVector Local = Pool.GetActorTransform().InverseTransformPosition(GroundPoint);
        // Use the traced floor, not the elevated ankle. Tracks and boards above the water stay dry.
        if (!Pool.CoversFloor(Local) || !Pool.SurfaceMaterial) continue;
        UPhysicalMaterial* Cover = Pool.SurfaceMaterial->GetPhysicalMaterial();
        if (Cover && Cover != GEngine->DefaultPhysMaterial) return Cover;
    }
    return nullptr;
}

void ASeepPool::CheckFeet()
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    if (!State) return;
    TMap<TWeakObjectPtr<ACharacter>, FContactState> Next;
    static const FName Toes[] = { TEXT("ball_l"), TEXT("ball_r") };
    static const FName Ankles[] = { TEXT("foot_l"), TEXT("foot_r") };
    for (const APlayerState* Player : State->PlayerArray)
    {
        ACharacter* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
        if (!Character ||
            FVector::DistSquared2D(Character->GetActorLocation(), GetActorLocation()) >
            FMath::Square(FMath::Max(SurfaceSize.X, SurfaceSize.Y) * 0.5 + 120.)) continue;
        const auto* Movement = Character->GetCharacterMovement();
        if (!Movement) continue;
        const FContactState Previous = Contacts.FindRef(Character);
        if (Movement->IsFalling() && Movement->Velocity.Z < 0.)
        {
            Next.FindOrAdd(Character).FallSpeed = FMath::Max(Previous.FallSpeed, float(-Movement->Velocity.Z));
            continue;
        }
        if (!Movement->IsMovingOnGround()) continue;
        const FVector LocalFloor = GetActorTransform().InverseTransformPosition(Movement->CurrentFloor.HitResult.ImpactPoint);
        const bool bWetLanding = Previous.FallSpeed >= 120.f && Movement->CurrentFloor.IsWalkableFloor() && CoversFloor(LocalFloor);
        if (bWetLanding)
        {
            const float Force = FMath::Clamp((Previous.FallSpeed - 120.f) / 650.f, 0.f, 1.f);
            const FVector Waterline = GetActorTransform().TransformPosition(FVector(LocalFloor.X, LocalFloor.Y, 0.6));
            Impact(Waterline, FMath::Lerp(1.8f, 2.8f, Force), FMath::Lerp(0.62f, 1.f, Force));
            if (LandingSound)
                UGameplayStatics::PlaySoundAtLocation(this, LandingSound, Waterline,
                    FMath::Lerp(0.55f, 1.f, Force), FMath::Lerp(1.10f, 0.86f, Force), 0.f, Attenuation);
        }
        const auto* Mesh = Character->GetMesh();
        uint8 Current = 0;
        for (int32 Foot = 0; Mesh && Foot < UE_ARRAY_COUNT(Toes); ++Foot)
        {
            const bool bHasToe = Mesh->DoesSocketExist(Toes[Foot]);
            const FName ContactBone = bHasToe ? Toes[Foot] : Ankles[Foot];
            if (!bHasToe && !Mesh->DoesSocketExist(ContactBone)) continue;
            const FVector Local = GetActorTransform().InverseTransformPosition(Mesh->GetSocketLocation(ContactBone));
            const uint8 Bit = 1 << Foot;
            const float ContactHeight = (bHasToe ? 12.f : 20.f) + ((Previous.PlantedFeet & Bit) ? 4.f : 0.f);
            if (!IsInsideWetFootprint(Local) || Local.Z < -12 || Local.Z > ContactHeight) continue;
            Current |= Bit;
            if (!bWetLanding && !(Previous.PlantedFeet & Bit) && Character->GetVelocity().SizeSquared2D() > 225.)
                Impact(GetActorTransform().TransformPosition(FVector(Local.X, Local.Y, 0.6)), 1.45f, 0.46f);
        }
        if (Current) Next.FindOrAdd(Character).PlantedFeet = Current;
    }
    Contacts = MoveTemp(Next);
}

void ASeepPool::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    FootClock -= DeltaSeconds;
    if (FootClock <= 0)
    {
        const bool bNear = IsNearListener();
        if (bNear != bNearby)
        {
            SetActorTickInterval(bNear ? 0.f : 0.24f);
            ResetDrop();
            Contacts.Reset();
            bNearby = bNear;
            DeltaSeconds = 0.f; // The new drop starts when the listener arrives.
        }
        FootClock = bNearby ? 0.055f : 0.24f;
        if (bNearby) CheckFeet();
    }
    if (!bNearby || DripSource.Z <= 0) return;
    FallClock += DeltaSeconds;
    if (FallClock <= -FormationDuration) return;

    // Anchor the top of the 100 cm sphere to the crack until the bead detaches.
    const float ReleaseRadius = FMath::Min(1.6f, static_cast<float>(DropOrigin.Z) * 0.45f);
    if (FallClock < 0.f)
    {
        const float Progress = 1.f + FallClock / FormationDuration;
        const float Growth = FMath::SmoothStep(0.f, 0.82f, Progress);
        const float Stretch = FMath::SmoothStep(0.68f, 1.f, Progress);
        const float Width = ReleaseRadius * Growth * FMath::Lerp(0.9f, 0.75f, Stretch);
        const float Height = ReleaseRadius * Growth * FMath::Lerp(0.67f, 1.f, Stretch);
        Drop->SetRelativeScale3D(FVector(Width, Width, Height) / 50.f);
        Drop->SetRelativeLocation(DropOrigin - FVector(0, 0, Height));
        Drop->SetVisibility(true);
        return;
    }

    const float Height = DropOrigin.Z - ReleaseRadius - 490.f * FallClock * FallClock;
    if (Height <= 0)
    {
        const FVector Location = GetActorTransform().TransformPosition(FVector(DropOrigin.X, DropOrigin.Y, 0.6));
        Impact(Location, 1.f, 0.14f);
        if (DripSound)
            UGameplayStatics::PlaySoundAtLocation(this, DripSound, Location, 0.46f, FMath::FRandRange(0.87f, 1.15f), 0.f, Attenuation);
        ResetDrop();
        return;
    }
    Drop->SetRelativeLocation(FVector(DropOrigin.X, DropOrigin.Y, Height));
    const float Width = ReleaseRadius * 0.75f;
    Drop->SetRelativeScale3D(FVector(Width, Width, ReleaseRadius * (1.f + FMath::Min(2.25f, FallClock * 3.75f))) / 50.f);
    Drop->SetVisibility(true);
}
