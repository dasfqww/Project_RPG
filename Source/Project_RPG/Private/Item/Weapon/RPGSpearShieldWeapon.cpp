#include "Item/Weapon/RPGSpearShieldWeapon.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearShieldWeapon)

ARPGSpearShieldWeapon::ARPGSpearShieldWeapon()
{
	WeaponType = ERPGGladiatorWeaponType::SpearShield;
	WeaponHandType = EWeaponHandType::TwoHand;
	DrawnPresentationSocket = TEXT("hand_r");
	bUseLegacyStowMontage = false;
	ShieldMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMesh"));
	ShieldMesh->SetupAttachment(GetRootComponent());
	ShieldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMesh->SetGenerateOverlapEvents(false);
}

void ARPGSpearShieldWeapon::ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn)
{
	Super::ApplyCarryAttachment(Mesh, bDrawn);
	const FName Socket = bDrawn ? FName(TEXT("hand_l")) : StowedPresentationSocket;
	const FTransform& Offset = bDrawn ? ShieldDrawnOffset : ShieldStowedOffset;
	if (Mesh.DoesSocketExist(Socket)
		&& ShieldMesh->AttachToComponent(&Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket))
	{
		ShieldMesh->SetRelativeLocationAndRotation(Offset.GetTranslation(), Offset.GetRotation());
	}
}
