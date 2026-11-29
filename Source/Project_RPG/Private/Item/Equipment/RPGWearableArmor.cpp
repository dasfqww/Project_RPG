#include "Item/Equipment/RPGWearableArmor.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGWearableArmor)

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
	// Owner and attachment can arrive separately on a newly relevant client.
	const ACharacter* Wearer = Cast<ACharacter>(GetOwner());
	USkinnedMeshComponent* Leader = Cast<USkinnedMeshComponent>(Armor->GetAttachParent());
	if (!Leader && Wearer) Leader = Wearer->GetMesh();
	Armor->SetLeaderPoseComponent(Leader);
	Armor->SetVisibility(Leader != nullptr);
}
