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
    DropOrigin = DripSource + FVector(FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(-1.5f, 1.5f), 0);
    Drop->SetVisibility(false);
}

void ASeepPool::Impact(const FVector& Location, bool bFoot)
{
    static const FName Rings[] = { TEXT("Impact0"), TEXT("Impact1"), TEXT("Impact2"), TEXT("Impact3") };
    if (Water)
        Water->SetVectorParameterValue(Rings[RingIndex++ % UE_ARRAY_COUNT(Rings)],
            FLinearColor(Location.X, Location.Y, GetWorld()->GetTimeSeconds(), RippleStrength * (bFoot ? 1.45f : 1.f)));
    if (SplashEffect)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SplashEffect, Location, FRotator::ZeroRotator,
            FVector(bFoot ? 0.46f : 0.14f), true, true, ENCPoolMethod::AutoRelease);
    if (!bFoot && DripSound)
        UGameplayStatics::PlaySoundAtLocation(this, DripSound, Location, 0.46f, FMath::FRandRange(0.87f, 1.15f), 0.f, Attenuation);
}

bool ASeepPool::IsInsideWetFootprint(const FVector& LocalPoint) const
{
    if (SurfaceSize.X <= 0 || SurfaceSize.Y <= 0) return false;
    const FVector2D UV(2. * LocalPoint.X / SurfaceSize.X, 2. * LocalPoint.Y / SurfaceSize.Y);
    return UV.SizeSquared() <= 0.78;
}

UPhysicalMaterial* ASeepPool::FindGroundCover(UWorld& World, const FVector& GroundPoint)
{
    for (TActorIterator<ASeepPool> It(&World); It; ++It)
    {
        const ASeepPool& Pool = **It;
        const FVector Local = Pool.GetActorTransform().InverseTransformPosition(GroundPoint);
        // Use the traced floor, not the elevated ankle. Tracks and boards above the water stay dry.
        if (Local.Z < -12. || Local.Z > 0.5 || !Pool.IsInsideWetFootprint(Local) || !Pool.SurfaceMaterial) continue;
        UPhysicalMaterial* Cover = Pool.SurfaceMaterial->GetPhysicalMaterial();
        if (Cover && Cover != GEngine->DefaultPhysMaterial) return Cover;
    }
    return nullptr;
}

void ASeepPool::CheckFeet()
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    if (!State) return;
    TMap<TWeakObjectPtr<ACharacter>, uint8> Next;
    static const FName Toes[] = { TEXT("ball_l"), TEXT("ball_r") };
    static const FName Ankles[] = { TEXT("foot_l"), TEXT("foot_r") };
    for (const APlayerState* Player : State->PlayerArray)
    {
        ACharacter* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
        if (!Character || !Character->GetCharacterMovement()->IsMovingOnGround() ||
            FVector::DistSquared2D(Character->GetActorLocation(), GetActorLocation()) >
            FMath::Square(FMath::Max(SurfaceSize.X, SurfaceSize.Y) * 0.5 + 120.)) continue;
        const auto* Mesh = Character->GetMesh();
        const uint8 Previous = PlantedFeet.FindRef(Character);
        uint8 Current = 0;
        for (int32 Foot = 0; Mesh && Foot < UE_ARRAY_COUNT(Toes); ++Foot)
        {
            const bool bHasToe = Mesh->DoesSocketExist(Toes[Foot]);
            const FName ContactBone = bHasToe ? Toes[Foot] : Ankles[Foot];
            if (!bHasToe && !Mesh->DoesSocketExist(ContactBone)) continue;
            const FVector Local = GetActorTransform().InverseTransformPosition(Mesh->GetSocketLocation(ContactBone));
            const uint8 Bit = 1 << Foot;
            const float ContactHeight = (bHasToe ? 12.f : 20.f) + ((Previous & Bit) ? 4.f : 0.f);
            if (!IsInsideWetFootprint(Local) || Local.Z < -12 || Local.Z > ContactHeight) continue;
            Current |= Bit;
            if (!(Previous & Bit) && Character->GetVelocity().SizeSquared2D() > 225.)
                Impact(GetActorTransform().TransformPosition(FVector(Local.X, Local.Y, 0.6)), true);
        }
        if (Current) Next.Add(Character, Current);
    }
    PlantedFeet = MoveTemp(Next);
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
            PlantedFeet.Reset();
            bNearby = bNear;
        }
        FootClock = bNearby ? 0.055f : 0.24f;
        if (bNearby) CheckFeet();
    }
    if (!bNearby || DripSource.Z <= 0) return;
    FallClock += DeltaSeconds;
    if (FallClock < 0) return;

    const float Height = DropOrigin.Z - 490.f * FallClock * FallClock;
    if (Height <= 0)
    {
        Impact(GetActorTransform().TransformPosition(FVector(DropOrigin.X, DropOrigin.Y, 0.6)), false);
        ResetDrop();
        return;
    }
    Drop->SetRelativeLocation(FVector(DropOrigin.X, DropOrigin.Y, Height));
    Drop->SetRelativeScale3D(FVector(0.024, 0.024, 0.032 + FMath::Min(0.072f, FallClock * 0.12f)));
    Drop->SetVisibility(true);
}
