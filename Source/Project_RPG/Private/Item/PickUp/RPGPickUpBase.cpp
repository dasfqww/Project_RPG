// Fill out your copyright notice in the Description page of Project Settings.


#include "Item/PickUp/RPGPickUpBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Item/PickUp/RPGLootPresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LatentActions.h"
#include "Components/SphereComponent.h"
#include "Character/RPGPlayer.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "RPGGameplayTags.h"
#include "Item/RPGItemBase.h"
#include "Component/Item/RPGItemComponent.h"
#include "Component/RPGItemCommandComponent.h"
#include "Component/RPGPickupGrantComponent.h"
#include "Controller/RPGPlayerController.h"
#include "UI/RPGItemNameWidget.h"
#include "Components/WidgetComponent.h"
#include "Components/TextBlock.h"
#include "FunctionLibrary/RPGCoreFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Manager/ObjectManager.h"
#include "Manager/DataManager.h"
#include "Item/Fragment/RPGItemFragment.h"

#include "RPGDebugHelper.h"

namespace
{
TOptional<ERPGLootRarity> FindDropRarity(const ARPGPickUpBase& Pickup, const FGameplayTag& Tag)
{
    const UGameInstance* GameInstance = Pickup.GetGameInstance();
    const UDataManager* DataManager = GameInstance ? GameInstance->GetSubsystem<UDataManager>() : nullptr;
    FRPGItemDefinitionView Definition;
    if (!DataManager || !DataManager->TryGetItemDefinitionViewByTag(Tag, Definition)) return {};
    switch (Definition.Rarity)
    {
    case ERPGItemRarity::Common: return ERPGLootRarity::Common;
    case ERPGItemRarity::Uncommon: return ERPGLootRarity::Uncommon;
    case ERPGItemRarity::Rare: return ERPGLootRarity::Rare;
    case ERPGItemRarity::Epic: return ERPGLootRarity::Epic;
    case ERPGItemRarity::Unique: return ERPGLootRarity::Unique;
    case ERPGItemRarity::Legendary: return ERPGLootRarity::Legendary;
    default: return {};
    }
}
}

// Sets default values
ARPGPickUpBase::ARPGPickUpBase()
{
    PrimaryActorTick.bCanEverTick = false;
    PickupGrantComponent = CreateDefaultSubobject<URPGPickupGrantComponent>(TEXT("PickupGrant"));
    LootPresentation = CreateDefaultSubobject<URPGLootPresentationComponent>(TEXT("LootPresentation"));

    PickupMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));
    PickupMesh->SetSimulatePhysics(true);
    SetRootComponent(PickupMesh);
    //Mesh->SetupAttachment(GetRootComponent());

    //PickUpCollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickUpCollisionSphere"));
    //PickUpCollisionSphere->SetupAttachment(PickupMesh);
    //PickUpCollisionSphere->InitSphereRadius(50.f);
    //PickUpCollisionSphere->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnPickUpCollisionSphereBeginOverlap);

    ItemTextWidgetComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("WidgetComponent"));
    ItemTextWidgetComponent->SetupAttachment(GetRootComponent());

    bReplicates = true;
    SetReplicateMovement(true);
}

void ARPGPickUpBase::BeginPlay()
{
    Super::BeginPlay();

    //InitializePickUp(URPGItemBase::StaticClass(), ItemQuantity);
    InteractableData = InstanceInteractableData;
    if (HasAuthority()) LootPresentation->InitializeRestingDrop(PickupDropId, FindDropRarity(*this, ItemManifest.GetItemTag()));
}

void ARPGPickUpBase::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // Generate on the spawned authority instance, never in a CDO/asset constructor.
    if (HasAuthority() && !PickupDropId.IsValid()) PickupDropId = FGuid::NewGuid();
}

void ARPGPickUpBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps); 

    DOREPLIFETIME(ThisClass, ItemManifest);
    DOREPLIFETIME(ThisClass, PickupDropId);
    DOREPLIFETIME(ThisClass, bIsAvailableForPickup);
    DOREPLIFETIME(ThisClass, bTimedPickupReserved);
}

void ARPGPickUpBase::SuspendPoolPhysics()
{
    PickupMesh->SetSimulatePhysics(false);
}

bool ARPGPickUpBase::InitItemManifest(FItemManifest CopyOfManifest, FName InPoolName)
{
    if (!HasAuthority() || (PickupGrantComponent && PickupGrantComponent->IsPending())) return false;
    // Pool reuse / fresh manifest means a NEW logical drop. Pending grants cannot reinitialize it.
    PickupDropId = FGuid::NewGuid();
    bTimedPickupReserved = false;
    TimedPickupController.Reset();
    ItemManifest = CopyOfManifest;
    OwningPoolName = InPoolName;
    bIsAvailableForPickup = true;
    LootPresentation->InitializeRestingDrop(PickupDropId, FindDropRarity(*this, ItemManifest.GetItemTag()));
    LootPresentation->SetPickupAvailable(true);
    SetActorHiddenInGame(false);
    ForceNetUpdate();
    const FGuid ActivatedDropId = PickupDropId;
    SetActorEnableCollision(true);
    if (IsValid(this) && bIsAvailableForPickup && PickupDropId == ActivatedDropId && !InPoolName.IsNone())
    {
        const ARPGPickUpBase* Defaults = GetClass()->GetDefaultObject<ARPGPickUpBase>();
        PickupMesh->SetSimulatePhysics(Defaults->PickupMesh->BodyInstance.bSimulatePhysics);
    }
    return IsValid(this);
}

void ARPGPickUpBase::InitializeDropPresentation(const FVector& Origin, const int32 Seed, const FHitResult* Ground)
{
    if (!HasAuthority() || IsActorBeingDestroyed() || !bIsAvailableForPickup ||
        (PickupGrantComponent && PickupGrantComponent->IsPending())) return;
    if (!PickupDropId.IsValid()) PickupDropId = FGuid::NewGuid();
    LootPresentation->InitializeRestingDrop(PickupDropId, FindDropRarity(*this, ItemManifest.GetItemTag()));
    if (LootPresentation->BeginDropFlight(PickupDropId, Origin, Seed, Ground))
        PickupMesh->SetSimulatePhysics(false);
}

bool ARPGPickUpBase::IsAvailableForPickup() const
{
    return bIsAvailableForPickup && (!LootPresentation || !LootPresentation->IsInFlight());
}

bool ARPGPickUpBase::CanOfferInteraction() const
{
    return IsAvailableForPickup() && !IsHidden() && !bTimedPickupReserved;
}

bool ARPGPickUpBase::IsInstantPickup() const
{
    const float Duration = InteractableData.InteractionDuration;
    return FMath::IsFinite(Duration) && Duration >= 0.f && FMath::IsNearlyZero(Duration, .1f);
}

bool ARPGPickUpBase::CanSubmitPickup(const APlayerController* Controller) const
{
    return IsValid(Controller) && IsAvailableForPickup() && !IsHidden() &&
        (bTimedPickupReserved ? bCompletingTimedPickup && TimedPickupController.Get() == Controller : IsInstantPickup());
}

bool ARPGPickUpBase::TryBeginServerTimedInteraction(APlayerController& Controller)
{
    if (!HasAuthority() || !CanOfferInteraction() || !CanApproveRidingTimedInteraction(&Controller)) return false;
    TimedPickupController = &Controller;
    bTimedPickupReserved = true;
    ForceNetUpdate();
    return true;
}

void ARPGPickUpBase::EndServerTimedInteraction(const FGuid& Identity, bool bCompleted)
{
    if (!HasAuthority() || !bTimedPickupReserved || PickupDropId != Identity) return;
    if (auto* Controller = TimedPickupController.Get(); Controller && bCompleted)
    {
        TGuardValue<bool> Completing(bCompletingTimedPickup, true);
        TakePickup(Controller);
    }
    if (PickupDropId != Identity || IsActorBeingDestroyed()) return;
    TimedPickupController.Reset();
    bTimedPickupReserved = false;
    ForceNetUpdate();
}

//void ARPGPickUpBase::InitializePickUp(const TSubclassOf<URPGItemBase> BaseClass, const int32 InQuantity)
//{
//    if (ItemDataTable&&!DesiredItemID.IsNone())
//    {
//        const FRPGItemData* ItemData = ItemDataTable->FindRow<FRPGItemData>(DesiredItemID, DesiredItemID.ToString());
//
//        ItemReference = NewObject<URPGItemBase>(this, BaseClass);
//
//        ItemReference->ID = ItemData->ID;
//        ItemReference->ItemType = ItemData->ItemType;
//        ItemReference->ItemGrade = ItemData->ItemGrade;
//        ItemReference->Statistics = ItemData->ItemStstistics;
//        ItemReference->NumericData = ItemData->ItemNumericData;
//        ItemReference->TextData = ItemData->ItemTextData;
//        ItemReference->AssetData = ItemData->ItemAssetData;
//
//        InQuantity <= 0 ? ItemReference->SetQuantity(1) : ItemReference->SetQuantity(InQuantity);
//
//        PickupMesh->SetStaticMesh(ItemData->ItemAssetData.Mesh);
//
//        //�����丵 �Ұ�
//        if (ItemTextWidgetComponent)
//        {
//            // ������ ���������� �����Ǿ� �ִ��� Ȯ��
//            UUserWidget* Widget = ItemTextWidgetComponent->GetWidget();
//            if (Widget)
//            {
//                // URPGItemNameWidget�� �ؽ�Ʈ�� �����ϰ� �ִٰ� ����
//                URPGItemNameWidget* ItemWidget = Cast<URPGItemNameWidget>(Widget);
//                if (ItemWidget)
//                {
//                    // ������ �̸��� ������ �ؽ�Ʈ�� �����Ͽ� ����
//                    FString ItemText = FString::Printf(TEXT("%s [x%d]"),
//                        *ItemReference->TextData.Name.ToString(), InQuantity);
//                    ItemWidget->ItemNameText->SetText(FText::FromString(ItemText));  // �ؽ�Ʈ ����
//                }
//            }
//        }
//
//        UpdateInteractableData();
//    }
//}


void ARPGPickUpBase::InitializeDrop(URPGItemBase* ItemToDrop, const int32 InQuantity)
{
    //ItemReference = ItemToDrop;
    ////InQuantity <= 0 ? ItemReference->SetQuantity(1) : ItemReference->SetQuantity(InQuantity);
    //ItemReference->NumericData.Weight = ItemToDrop->GetItemSingleWeight();
    //// �޽� ����
    //if (PickupMesh && ItemToDrop->AssetData.Mesh)
    //{
    //    PickupMesh->SetStaticMesh(ItemToDrop->AssetData.Mesh);
    //}

    //if (ItemTextWidgetComponent)
    //{
    //    // ������ ���������� �����Ǿ� �ִ��� Ȯ��
    //    UUserWidget* Widget = ItemTextWidgetComponent->GetWidget();
    //    if (Widget)
    //    {
    //        // URPGItemNameWidget�� �ؽ�Ʈ�� �����ϰ� �ִٰ� ����
    //        URPGItemNameWidget* ItemWidget = Cast<URPGItemNameWidget>(Widget);
    //        if (ItemWidget)
    //        {
    //            // ������ �̸��� ������ �ؽ�Ʈ�� �����Ͽ� ����
    //            FString ItemText = FString::Printf(TEXT("%s [x%d]"),
    //                *ItemReference->TextData.Name.ToString(), InQuantity);
    //            ItemWidget->ItemNameText->SetText(FText::FromString(ItemText));  // �ؽ�Ʈ ����
    //        }
    //    }
    //}

    UpdateInteractableData();
}

//void ARPGPickUpBase::OnPickUpCollisionSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent,
//    AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, 
//    const FHitResult& SweepResult)
//{
//
//}

void ARPGPickUpBase::BeginFocus()
{
    LootPresentation->SetFocused(true);
    if (PickupMesh)
    {
        PickupMesh->SetRenderCustomDepth(true);
    }
}

bool ARPGPickUpBase::CanInitializeServerDropQuantity(const int32 Quantity) const
{
    const FStackableFragment* Stack = ItemManifest.GetFragmentOfType<FStackableFragment>();
    return Quantity > 0 && Quantity <= MAX_int8 && ItemManifest.GetItemTag().IsValid() &&
        ItemManifest.GetItemCategory() != EItemCategory::None &&
        (Stack ? Stack->GetMaxQuantity() >= 1 && Quantity <= Stack->GetMaxQuantity() : Quantity == 1);
}

bool ARPGPickUpBase::InitializeServerDropQuantity(const int32 Quantity)
{
    if (!HasAuthority() || IsActorBeingDestroyed() || !bIsAvailableForPickup || IsHidden() ||
        (PickupGrantComponent && PickupGrantComponent->IsPending()) || Quantity <= 0 || Quantity > MAX_int8 ||
        !CanInitializeServerDropQuantity(Quantity))
    {
        return false;
    }
    FStackableFragment* Stack = ItemManifest.GetFragmentOfTypeMutable<FStackableFragment>();
    if (Stack ? Stack->GetMaxQuantity() < 1 || Quantity > Stack->GetMaxQuantity() : Quantity != 1)
    {
        return false;
    }
    if (Stack) Stack->SetQuantity(Quantity);
    ItemQuantity = Quantity;
    InstanceInteractableData.Quantity = Quantity;
    // Preserve the authored/native pickup's name and interaction action.
    InteractableData.Quantity = Quantity;
    ForceNetUpdate();
    return true;
}

void ARPGPickUpBase::EndFocus()
{
    LootPresentation->SetFocused(false);
    if (PickupMesh)
    {
        PickupMesh->SetRenderCustomDepth(false);
    }
}

void ARPGPickUpBase::BeginInteract()
{
    Debug::Print("begininteract..");
}

void ARPGPickUpBase::EndInteract()
{
    Debug::Print("endinteract..");

}

void ARPGPickUpBase::Interact(APlayerController* PlayerController)
{        
    if (IsInstantPickup() && CanOfferInteraction()) TakePickup(PlayerController);
}

void ARPGPickUpBase::UpdateInteractableData()
{
    InstanceInteractableData.InteractableType = EInteractableType::PickUp;
    /*InstanceInteractableData.Action = ItemReference->TextData.InteractionText;
    InstanceInteractableData.Name = ItemReference->TextData.Name;
    InstanceInteractableData.Quantity = ItemReference->Quantity;*/
    InteractableData = InstanceInteractableData;
}

void ARPGPickUpBase::TakePickup(APlayerController* PlayerController)
{ 
    if (!bIsAvailableForPickup || !IsValid(PlayerController)) return;
    if (URPGItemCommandComponent* Commands =
        PlayerController->FindComponentByClass<URPGItemCommandComponent>())
    {
        Commands->ServerPickupItem(this);
    }
}

bool ARPGPickUpBase::CanApproveRidingTimedInteraction(APlayerController* Controller) const
{
    const APawn* Pawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
    const auto* Commands = IsValid(Controller) ? Controller->FindComponentByClass<URPGItemCommandComponent>() : nullptr;
    const float Range = Commands ? Commands->GetMaximumPickupDistance() : 0;
    return !IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown
        && IsValid(Controller) && !Controller->IsActorBeingDestroyed() && IsValid(Pawn) && !Pawn->IsActorBeingDestroyed()
        && Pawn->GetWorld() == GetWorld() && Controller->GetWorld() == GetWorld()
        && (!HasAuthority() || !bTimedPickupReserved ||
            (TimedPickupController.Get() == Controller && IsAvailableForPickup() && !IsHidden()))
        && GetPickupDropId().IsValid() && FMath::IsFinite(Range) && Range > 0
        && FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) <= FMath::Square(Range);
}

//void ARPGPickUpBase::OnPickedUp()
//{
//}

void ARPGPickUpBase::PresentConfirmedPickup(APawn* Collector)
{
    if (HasAuthority() && CollectMontage && IsValid(Collector))
    {
        MulticastPresentPickup(Collector);
    }
}

void ARPGPickUpBase::MulticastPresentPickup_Implementation(APawn* Collector)
{
    if (GetNetMode() == NM_DedicatedServer || !CollectMontage || CollectMontage->HasRootMotion()) return;

    const ACharacter* Character = Cast<ACharacter>(Collector);
    USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
    UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
    if (!Anim || !Mesh->GetSkeletalMeshAsset() || Mesh->GetSkeletalMeshAsset()->GetSkeleton() != CollectMontage->GetSkeleton()
        || !Character->GetCharacterMovement()->IsMovingOnGround() || Character->IsPlayingRootMotion()) return;

    const UAnimMontage* ActiveMontage = Anim->GetCurrentActiveMontage();
    if (ActiveMontage && ActiveMontage != CollectMontagePredecessor) return;
    if (ActiveMontage) Anim->Montage_Stop(0.15f, ActiveMontage);

    Anim->Montage_Play(CollectMontage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false);
}

void ARPGPickUpBase::PickedUp()
{
    if (!HasAuthority() || (PickupGrantComponent && PickupGrantComponent->IsPending())) return;

    LootPresentation->NotifyCollected();
    bIsAvailableForPickup = false;
    ForceNetUpdate();

    if (!OwningPoolName.IsNone())
    {
        SuspendPoolPhysics();
        UObjectManager::Get<UObjectManager>(this)->Despawn(
            OwningPoolName, this, true);
    }
    else
    {
        Destroy();
    }
}

bool ARPGPickUpBase::TryClaimPickup()
{
    if (!HasAuthority() || !IsAvailableForPickup() || IsHidden())
    {
        return false;
    }

    bIsAvailableForPickup = false;
    LootPresentation->SetPickupAvailable(false);
    ForceNetUpdate();
    return true;
}

void ARPGPickUpBase::ReleasePickupClaim()
{
    if (!HasAuthority() || IsHidden() ||
        (PickupGrantComponent && PickupGrantComponent->IsPending()))
    {
        return;
    }

    bIsAvailableForPickup = true;
    LootPresentation->SetPickupAvailable(true);
    ForceNetUpdate();
}

void ARPGPickUpBase::SetPickupQuantity(int32 Quantity)
{
    if (!HasAuthority() || (PickupGrantComponent && PickupGrantComponent->IsPending()))
    {
        return;
    }

    if (FStackableFragment* Stackable =
        ItemManifest.GetFragmentOfTypeMutable<FStackableFragment>())
    {
        Stackable->SetQuantity(FMath::Max(Quantity, 1));
        ForceNetUpdate();
    }
}

void ARPGPickUpBase::OnRep_PickupAvailability()
{
    SetActorEnableCollision(bIsAvailableForPickup && !IsHidden());
    LootPresentation->SetPickupAvailable(bIsAvailableForPickup);
}

//#if WITH_EDITOR
//void ARPGPickUpBase::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
//{
//    Super::PostEditChangeProperty(PropertyChangedEvent);
//
//    const FName ChangedPropertyName = 
//        PropertyChangedEvent.Property ? PropertyChangedEvent.Property->GetFName() : NAME_None;
//
//    if (ChangedPropertyName == GET_MEMBER_NAME_CHECKED(ARPGPickUpBase, DesiredItemID))
//    {
//        if (ItemDataTable)
//        {
//            const FString ContextString{ DesiredItemID.ToString() };
//
//            if (const FRPGItemData* ItemData=
//                ItemDataTable->FindRow<FRPGItemData>(DesiredItemID, DesiredItemID.ToString()))
//            {
//                PickupMesh->SetStaticMesh(ItemData->ItemAssetData.Mesh);
//            }
//        }
//    }
//}
//#endif
