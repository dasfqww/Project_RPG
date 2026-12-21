#include "Item/Equipment/RPGWearableArmor.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGWearableArmor)

namespace
{
	// Only these five authored parts have a matching PlayerBaseB cut.
	struct FArmorFit
	{
		const TCHAR* Original;
		const TCHAR* Fitted;
	};

	constexpr FArmorFit Fits[] = {
		{TEXT("SKM_DKM_Armor"), TEXT("SKM_PlayerB_Armor")},
		{TEXT("SKM_DKM_Gauntlets"), TEXT("SKM_PlayerB_Gauntlets")},
		{TEXT("SKM_DKM_Pants"), TEXT("SKM_PlayerB_Pants")},
		{TEXT("SKM_DKM_Boots"), TEXT("SKM_PlayerB_Boots")},
		{TEXT("SKM_DKM_Helmet"), TEXT("SKM_PlayerB_Helmet")}
	};

	bool UsesPlayerBody(const USkinnedMeshComponent* Body)
	{
		return IsValid(Body) && Body->GetSkinnedAsset() &&
			Body->GetSkinnedAsset()->GetPathName() == TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB.SKM_PlayerBaseB");
	}

	const FArmorFit* FindFit(const USkeletalMesh* Mesh)
	{
		if (!Mesh || !Mesh->GetOutermost()->GetName().StartsWith(
			TEXT("/Game/Characters/Packs/Dark_Knight/Dark_Knight_Male/Meshes/Parts/"))) return nullptr;
		for (const FArmorFit& Fit : Fits)
		{
			if (Mesh->GetFName() == Fit.Original) return &Fit;
		}
		return nullptr;
	}

	// Re-evaluate all parts on changes only. Two items can cover the same
	// cuff, and a replacement actor may arrive before the old one goes away.
	void RefreshCoverage(USkinnedMeshComponent* Body, const AActor* Exclude = nullptr)
	{
		if (!UsesPlayerBody(Body)) return;
		TArray<FName, TInlineAllocator<5>> Parts;
		for (USceneComponent* Child : Body->GetAttachChildren())
		{
			auto* Part = Cast<USkeletalMeshComponent>(Child);
			if (IsValid(Part) && IsValid(Part->GetOwner()) && Part->GetOwner() != Exclude &&
				Part->GetOwner()->IsA<ARPGWearableArmor>() && Part->LeaderPoseComponent.Get() == Body &&
				Part->IsVisible() && Part->GetSkeletalMeshAsset())
			{
				Parts.Add(Part->GetSkeletalMeshAsset()->GetFName());
			}
		}
		auto Cover = [Body](FName Slot, bool bCovered)
		{
			const int32 Index = Body->GetMaterialIndex(Slot);
			if (Index != INDEX_NONE && Body->IsMaterialSectionShown(Index, 0) == bCovered)
				Body->ShowMaterialSection(Index, Index, !bCovered, 0);
		};
		const bool bChest = Parts.Contains(FName(TEXT("SKM_PlayerB_Armor")));
		const bool bHands = Parts.Contains(FName(TEXT("SKM_PlayerB_Gauntlets")));
		const bool bLegs = Parts.Contains(FName(TEXT("SKM_PlayerB_Pants")));
		const bool bFeet = Parts.Contains(FName(TEXT("SKM_PlayerB_Boots")));
		const bool bHelmet = Parts.Contains(FName(TEXT("SKM_PlayerB_Helmet")));
		Cover(TEXT("Raven 0"), bHelmet);
		Cover(TEXT("Fit_Neck"), bHelmet);
		Cover(TEXT("Fit_Torso"), bChest);
		Cover(TEXT("Fit_Shirt"), bChest);
		Cover(TEXT("Carbon knit"), bChest);
		Cover(TEXT("Fit_Waist"), bChest);
		Cover(TEXT("Fit_Wrists"), bHands);
		Cover(TEXT("Fit_Hands"), bHands);
		Cover(TEXT("Fit_Trousers"), bLegs);
		Cover(TEXT("Fit_Boots"), bFeet);
		Cover(TEXT("Fit_Cuffs"), bLegs || bFeet);
	}
}

ARPGWearableArmor::ARPGWearableArmor()
{
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicateMovement(true);
	Armor = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Armor"));
	SetRootComponent(Armor);
	Armor->SetCollisionProfileName(TEXT("NoCollision"));
	Armor->SetGenerateOverlapEvents(false);
	Armor->SetCanEverAffectNavigation(false);
}

void ARPGWearableArmor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Armor->SetSkeletalMeshAsset(ArmorMesh);
}

void ARPGWearableArmor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	RefreshWearer();
	// Local equipment attaches the actor and applies its item transform after SpawnActor.
	if (!Armor->GetAttachParent() && GetNetMode() != NM_DedicatedServer)
		GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RefreshWearer);
}

void ARPGWearableArmor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (PendingFit) PendingFit->CancelHandle();
	RefreshCoverage(Armor->LeaderPoseComponent.Get(), this);
	Super::EndPlay(Reason);
}

void ARPGWearableArmor::OnRep_AttachmentReplication()
{
	Super::OnRep_AttachmentReplication();
	RefreshWearer();
}

void ARPGWearableArmor::OnRep_Owner()
{
	Super::OnRep_Owner();
	RefreshWearer();
}

void ARPGWearableArmor::RefreshWearer()
{
	const ACharacter* Wearer = Cast<ACharacter>(GetOwner());
	auto* Attached = Cast<USkinnedMeshComponent>(Armor->GetAttachParent());
	USkinnedMeshComponent* Leader = Attached;
	if (!Leader && Wearer) Leader = Wearer->GetMesh();
	if (auto* Previous = Armor->LeaderPoseComponent.Get(); Previous && Previous != Attached)
		RefreshCoverage(Previous, this);

	USkeletalMesh* Mesh = ArmorMesh;
	bool bCompiling = false;
	const auto* Fit = UsesPlayerBody(Attached) ? FindFit(ArmorMesh) : nullptr;
	if (Fit)
	{
		const FSoftObjectPath Path(FString::Printf(TEXT("/Game/Characters/PlayerBaseB/Fitted/%s.%s"),
			Fit->Fitted, Fit->Fitted));
		auto* Loaded = Cast<USkeletalMesh>(Path.ResolveObject());
		const bool bLoaded = IsValid(Loaded) && !Loaded->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad);
		if (bLoaded && Loaded->IsCompiling())
		{
			bCompiling = true;
			GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RefreshWearer);
		}
		else if (bLoaded)
		{
			Mesh = Loaded;
			// The legacy helmet's 1.14 scale is relative to the component origin.
			// This helmet has the fit baked around the head joint instead.
			if (Mesh->GetFName() == TEXT("SKM_PlayerB_Helmet"))
				Armor->SetRelativeTransform(FTransform::Identity);
		}
		else if (!PendingFit)
		{
			PendingFit = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
				FStreamableDelegate::CreateUObject(this, &ThisClass::RefreshWearer));
		}
	}
	const bool bChanged = Armor->GetSkeletalMeshAsset() != Mesh;
	if (bChanged) Armor->SetSkeletalMeshAsset(Mesh);
	Armor->SetLeaderPoseComponent(Leader, bChanged);
	// Keep the base outfit visible until the correct cut is ready, including
	// the interval between local spawn and attachment.
	const bool bWaiting = bCompiling || (Fit && Mesh == ArmorMesh && PendingFit && !PendingFit->HasLoadCompleted())
		|| (!Attached && UsesPlayerBody(Leader));
	Armor->SetVisibility(Leader && !bWaiting);
	RefreshCoverage(Attached);
	// Followers share the leader's previous-frame revision. Newly streamed morph
	// buffers have no history from the outgoing armor.
	if (bChanged && Fit && Mesh != ArmorMesh) Attached->ClearMotionVector();
}