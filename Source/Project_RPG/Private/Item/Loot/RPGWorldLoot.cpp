#include "Item/Loot/RPGWorldLoot.h"
#include "Item/Loot/RPGTreasureChest.h"
#include "DataTable/DropItemData.h"
#include "Item/PickUp/RPGPickUpBase.h"
#include "Component/RPGItemCommandComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Player/RPGPlayerState.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "RPGGameplayTags.h"
#include "Riding/RPGRidingComponent.h"

bool RPGWorldLoot::Validate(const TArray<FDropItem>& Drops)
{
    if (Drops.Num() > 32) return false;
    for (const auto& Drop : Drops)
    {
        if (!FMath::IsFinite(Drop.DropChance) || Drop.DropChance < 0 || Drop.DropChance > 1) return false;
        if (Drop.DropChance == 0) continue;
        const auto* Defaults = Drop.ItemClass ? Drop.ItemClass->GetDefaultObject<ARPGPickUpBase>() : nullptr;
        if (!IsValid(Defaults) || Drop.ItemClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
            !Defaults->CanInitializeServerDropQuantity(Drop.DropQuantity)) return false;
    }
    return true;
}
bool RPGWorldLoot::ReadDrops(const UDataTable* Table, FName Row, TArray<FDropItem>& Out)
{
    Out.Reset();
    if (!IsValid(Table) || Row.IsNone() || Table->GetRowStruct() != FItemDropTable::StaticStruct()) return false;
    const auto* Data = Table->FindRow<FItemDropTable>(Row, TEXT("World loot"), false);
    if (!Data || !Validate(Data->DropItemList)) return false;
    Out = Data->DropItemList; return true;
}
int32 RPGWorldLoot::Spawn(AActor& Source, const TArray<FDropItem>& FrozenDrops)
{
    return Spawn(Source, FrozenDrops, Source.GetActorLocation() + FVector::UpVector * 20.f);
}
int32 RPGWorldLoot::Spawn(AActor& Source, const TArray<FDropItem>& FrozenDrops, const FVector& PresentationOrigin)
{
    UWorld* World = Source.GetWorld();
    if (!Source.HasAuthority() || !World || World->bIsTearingDown || Source.IsActorBeingDestroyed() ||
        Source.GetActorLocation().ContainsNaN() || PresentationOrigin.ContainsNaN() || !Validate(FrozenDrops)) return 0;
    // Own a copy across Construction/BeginPlay and actor-spawn callbacks.
    const auto Drops = FrozenDrops;
    const FVector Start = Source.GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WorldLootLanding), false, &Source);
    const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    const auto TraceGround = [&](FHitResult& Hit, const FVector& Top, const FVector& Bottom)
    {
        if (World->LineTraceSingleByObjectType(Hit, Top, Bottom, Objects, Query) && Hit.ImpactNormal.Z >= .65f)
            return true;
        // Some walkable level meshes use a dynamic collision profile.
        if (!World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_Visibility, Query) || Hit.ImpactNormal.Z < .65f)
            return false;
        const auto* Surface = Hit.GetComponent();
        const auto* SurfaceActor = Hit.GetActor();
        return Surface && !Surface->IsSimulatingPhysics() && Surface->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block &&
            !Cast<APawn>(SurfaceActor) && !Cast<IInteractionInterface>(SurfaceActor);
    };
    FHitResult BaseHit;
    const bool bGround = TraceGround(BaseHit, Start + FVector::UpVector * 100.f, Start - FVector::UpVector * 300.f);
    const FVector Base = bGround ? BaseHit.ImpactPoint : Start;
    const float Yaw = FMath::FRandRange(0.f, 2.f * PI);
    int32 Count = 0, Index = 0;
    for (const auto& Drop : Drops)
    {
        if (!IsValid(&Source) || Source.IsActorBeingDestroyed()) break;
        if (Drop.DropChance == 0 || (Drop.DropChance < 1 && FMath::FRand() >= Drop.DropChance)) continue;
        const int32 Seed = Index++;
        const float Angle = Yaw + Seed * 2.39996323f;
        const float Radius = FMath::Min(180.f, 65.f + 22.f * FMath::Sqrt(static_cast<float>(Seed)));
        const FVector Candidate = Base + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
        const FHitResult* LandingHit = bGround ? &BaseHit : nullptr;
        FHitResult Ground, Wall;
        if (bGround && TraceGround(Ground, Candidate + FVector::UpVector * 120.f, Candidate - FVector::UpVector * 250.f) &&
            !World->LineTraceSingleByObjectType(Wall, Base + FVector::UpVector * 35.f,
                Ground.ImpactPoint + FVector::UpVector * 35.f, Objects, Query)) LandingHit = &Ground;
        const FVector Landing = LandingHit ? LandingHit->ImpactPoint : Base;
        bool bReady = false;
        FActorSpawnParameters Params;
        Params.CustomPreSpawnInitialization = [&bReady, LandingHit, Quantity=Drop.DropQuantity, Origin=PresentationOrigin, Seed](AActor* A)
        {
            auto* P = CastChecked<ARPGPickUpBase>(A);
            bReady = P->InitializeServerDropQuantity(Quantity);
            if (bReady) P->InitializeDropPresentation(Origin, Seed, LandingHit);
            else P->TryClaimPickup();
        };
        auto* Pickup = World->SpawnActor<ARPGPickUpBase>(Drop.ItemClass, Landing + FVector::UpVector * 5.f,
            FRotator::ZeroRotator, Params);
        if (IsValid(Pickup)) { if (bReady) ++Count; else Pickup->Destroy(); }
    }
    return Count;
}
ARPGPlayerState* RPGWorldLoot::Collector(const AActor& Target, APlayerController* Controller, const float Distance)
{
    const APawn* Pawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
    auto* State = IsValid(Controller) ? Controller->GetPlayerState<ARPGPlayerState>() : nullptr;
    auto* Commands = IsValid(Controller) ? Controller->FindComponentByClass<URPGItemCommandComponent>() : nullptr;
    FRPGItemOwnerRef Owner;
    Owner.Type = ERPGItemOwnerType::Character;
    if (State) Owner.OwnerId = State->GetBackendCharacterId();
    if (!Target.HasAuthority() || Target.IsActorBeingDestroyed() || Target.IsHidden() || !Target.GetWorld() || Target.GetWorld()->bIsTearingDown ||
        !IsValid(Pawn) || Pawn->IsActorBeingDestroyed() || Controller->IsActorBeingDestroyed() ||
        Pawn->GetWorld() != Target.GetWorld() || Controller->GetWorld() != Target.GetWorld() || !IsValid(State) ||
        !State->HasAuthenticatedCharacter() || !Commands ||
        !Commands->IsAuthenticatedItemOwner(Owner) || IsDungeonGameplayRevoked(Pawn) ||
        !FMath::IsFinite(Distance) || Distance <= 0 || Target.GetActorLocation().ContainsNaN() || Pawn->GetActorLocation().ContainsNaN() ||
        FVector::DistSquared(Pawn->GetActorLocation(), Target.GetActorLocation()) > FMath::Square(Distance)) return nullptr;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn, true);
    if (ASC && ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)) return nullptr;
    const auto* Riding = Pawn->FindComponentByClass<URPGRidingComponent>();
    if (Riding && Riding->GetRidingState().Mode != ERPGRidingMode::OnFoot) return nullptr;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WorldLootAccess), false, Pawn);
    Query.AddIgnoredActor(&Target);
    FVector SightPoint = Target.GetActorLocation();
    // Chest meshes can have a ground-level pivot. Trace to the visible body so
    // the floor beneath the chest does not incorrectly count as an obstruction.
    if (const auto* Chest = Cast<ARPGTreasureChest>(&Target); Chest && IsValid(Chest->ChestMesh) && Chest->ChestMesh->GetStaticMesh())
        SightPoint = Chest->ChestMesh->Bounds.Origin;
    if (SightPoint.ContainsNaN()) return nullptr;
    FHitResult Hit;
    if (Target.GetWorld()->LineTraceSingleByObjectType(Hit, Pawn->GetActorLocation(), SightPoint,
        FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return nullptr;
    return State;
}
