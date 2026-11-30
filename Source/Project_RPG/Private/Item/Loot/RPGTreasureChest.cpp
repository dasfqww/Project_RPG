#include "Item/Loot/RPGTreasureChest.h"
#include "Item/Loot/RPGLootSourceComponent.h"
#include "Item/Loot/RPGLootInteractionComponent.h"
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

    const TWeakObjectPtr<APawn> Opener(Controller->GetPawn());
    const TWeakObjectPtr<APlayerController> OpeningController(Controller);
    if (!LootSource->TryOpen(Controller, Identity) || !IsValid(this) || !OpeningMontage) return;

    OpeningServerTime = ReadServerTime();
    OnRep_OpeningTime();
    ForceNetUpdate();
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
    constexpr double LidStart = 0.80;
    constexpr double LidDuration = 0.28;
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
