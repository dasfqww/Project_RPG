// Fill out your copyright notice in the Description page of Project Settings.


#include "Item/Manifest/RPGItemManifest.h"
#include "Item/RPGItemBase.h"
#include "Item/PickUp/RPGPickUpBase.h"
#include "Item/Fragment/RPGItemFragment.h"
#include "UI/Composite/RPGCompositeBase.h"
#include "Manager/ObjectManager.h"

URPGItemBase* FItemManifest::Manifest(UObject* NewOuter) const
{
	URPGItemBase* Item = NewObject<URPGItemBase>(NewOuter, URPGItemBase::StaticClass());
	Item->SetItemManifest(*this);
	
	for (auto& Fragment : Item->GetItemManifestMutable().GetFragmentsMutable())
	{
		Fragment.GetMutable().Manifest();
	}
	//ClearFragments();

	return Item;
}

void FItemManifest::AssimilateInventoryFragments(URPGCompositeBase* Composite) const
{
	const auto& InventoryItemFragments = GetAllFragmentsOfType<FInventoryItemFragment>();
	for (const auto* Fragment : InventoryItemFragments)
	{
		Composite->ApplyFunction([Fragment](URPGCompositeBase* Widget)
		{
				Fragment->Assimilate(Widget);
		});

	}
}

bool FItemManifest::SpawnPickupActor(const UObject* WorldContextObject,
	const FVector& SpawnLocation, const FRotator& SpawnRotation)
{
	if (!IsValid(PickupActorClass) || !PickupActorClass->IsChildOf(ARPGPickUpBase::StaticClass())
		|| !IsValid(WorldContextObject))
	{
		return false;
	}

	const FName PoolName = TagName.IsNone() ? ItemTag.GetTagName() : TagName;
	UObjectManager* Objects = UObjectManager::Get(WorldContextObject);
	ARPGPickUpBase* ItemPickup = Cast<ARPGPickUpBase>(Objects->SpawnPooledObjectInactive(
		PoolName, PickupActorClass, FTransform(SpawnRotation, SpawnLocation),
		[](AActor* NewActor) { CastChecked<ARPGPickUpBase>(NewActor)->SuspendPoolPhysics(); }));
	if (!ItemPickup)
	{
		return false;
	}

	if (ItemPickup->InitItemManifest(*this, PoolName))
	{
		return true;
	}

	Objects->Despawn(PoolName, ItemPickup, false);
	return false;
}

void FItemManifest::ClearFragments()
{
	for (auto& Fragment : Fragments)
	{
		Fragment.Reset();
	}
	Fragments.Empty();
}
