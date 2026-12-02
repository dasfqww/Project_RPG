#include "Item/Loot/RPGTreasureChest.h"
#include "Item/Loot/RPGLootSourceComponent.h"
#include "Item/Loot/RPGLootInteractionComponent.h"
#include "Item/Loot/RPGWorldLoot.h"
#include "Item/PickUp/RPGPickUpBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    constexpr float LidStart = 0.80f;
    constexpr float LidDuration = 0.28f;

    struct FDeferredChestDrops
    {
        TArray<FDropItem> Drops;
        // The table may change or be released during the opening animation.
        TArray<TStrongObjectPtr<UClass>> PickupClasses;
    };
}
ARPGTreasureChest::ARPGTreasureChest()
{
    bReplicates = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    ChestMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChestMesh")); SetRootComponent(ChestMesh);
    LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
    LidHinge->SetupAttachment(ChestMesh);
    LidHinge->SetAbsolute(false, false, true);
    LootSource = CreateDefaultSubobject<URPGLootSourceComponent>(TEXT("LootSource"));
    InteractableData.InteractableType = EInteractableType::Container;
    InteractableData.Name = NSLOCTEXT("Loot", "Chest", "보물상자");
    InteractableData.Action = NSLOCTEXT("Loot", "Open", "열기");
}
void ARPGTreasureChest::Interact(APlayerController* Controller)
{
    if (!IsValid(Controller) || !CanOfferInteraction()) return;
    if (auto* Bridge = Controller->FindComponentByClass<URPGLootInteractionComponent>())
        Bridge->Request(*this, LootSource->GetSourceId());
}
bool ARPGTreasureChest::CanOfferInteraction() const
{
    return LootSource->GetUsedEvents() == 0;
}

void ARPGTreasureChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARPGTreasureChest, OpeningServerTime);
}

void ARPGTreasureChest::TryOpen(APlayerController* Controller, const FGuid& Identity)
{
    if (!HasAuthority() || !IsValid(Controller)) return;
    if (!OpeningMontage)
    {
        LootSource->TryOpen(Controller, Identity);
        return;
    }

    const TWeakObjectPtr<APawn> Opener(Controller->GetPawn());
    const TWeakObjectPtr<APlayerController> OpeningController(Controller);
    const auto Pending = MakeShared<FDeferredChestDrops>();
    if (!LootSource->ReserveOpen(Controller, Identity, Pending->Drops) || !IsValid(this)) return;
    for (const FDropItem& Drop : Pending->Drops)
    {
        if (Drop.ItemClass) Pending->PickupClasses.Emplace(Drop.ItemClass.Get());
    }

    OpeningServerTime = ReadServerTime();
    OnRep_OpeningTime();
    ForceNetUpdate();
    FTimerHandle OpenTimer;
    GetWorldTimerManager().SetTimer(OpenTimer, FTimerDelegate::CreateWeakLambda(this, [this, Pending]
    {
        if (!IsValid(LootSource) || !LootSource->IsRegistered()) return;
        // Start the visual flight just inside the top of the scaled body mesh.
        FVector Origin = GetActorLocation() + FVector::UpVector * 20.f;
        if (IsValid(ChestMesh) && ChestMesh->GetStaticMesh())
        {
            const FBoxSphereBounds& Bounds = ChestMesh->Bounds;
            Origin = Bounds.Origin + FVector::UpVector * FMath::Max(0.0, Bounds.BoxExtent.Z - 5.0);
        }
        RPGWorldLoot::Spawn(*this, Pending->Drops, Origin);
    }), LidStart + LidDuration, false);
    const APlayerController* CurrentController = OpeningController.Get();
    MulticastPlayOpening(CurrentController && CurrentController->GetPawn() == Opener.Get() ? Opener.Get() : nullptr);
}

double ARPGTreasureChest::ReadServerTime() const
{
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ARPGTreasureChest::OnRep_OpeningTime()
{
    if (OpeningServerTime >= 0.0 && GetNetMode() != NM_DedicatedServer) UpdateLid();
}

void ARPGTreasureChest::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateLid();
}

void ARPGTreasureChest::UpdateLid()
{
    const float Alpha = static_cast<float>(
        FMath::Clamp((ReadServerTime() - OpeningServerTime - LidStart) / LidDuration, 0.0, 1.0));
    const float Angle = FMath::InterpEaseInOut(0.f, -95.f, Alpha, 2.f);
    LidHinge->SetRelativeRotation(FRotator(0.f, 0.f, Angle));
    SetActorTickEnabled(Alpha < 1.f);
}

void ARPGTreasureChest::MulticastPlayOpening_Implementation(APawn* Opener)
{
    if (GetNetMode() == NM_DedicatedServer || !OpeningMontage || OpeningMontage->HasRootMotion()) return;

    const ACharacter* Character = Cast<ACharacter>(Opener);
    USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
    UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
    if (!Anim || !Mesh->GetSkeletalMeshAsset() || Mesh->GetSkeletalMeshAsset()->GetSkeleton() != OpeningMontage->GetSkeleton()
        || Character->IsPlayingRootMotion() || Anim->IsAnyMontagePlaying()) return;

    Anim->Montage_Play(OpeningMontage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false);
}
