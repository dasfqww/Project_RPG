// Fill out your copyright notice in the Description page of Project Settings.


#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/PackageName.h"

void ARPGPlayerWeapon::AssignGrantedAbilitySpecHandles(const TArray<FGameplayAbilitySpecHandle>& InSpecHandles)
{
	GrantedAbilitySpecHandles = InSpecHandles;
}

TArray<FGameplayAbilitySpecHandle> ARPGPlayerWeapon::GetGrantedAbilitySpecHandles() const
{
	return GrantedAbilitySpecHandles;
}

void ARPGPlayerWeapon::ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn)
{
	const FName Socket = bDrawn ? DrawnPresentationSocket : StowedPresentationSocket;
	const FTransform& Offset = bDrawn ? DrawnPresentationOffset : StowedPresentationOffset;
	if (Mesh.DoesSocketExist(Socket)
		&& AttachToComponent(&Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket))
	{
		GetRootComponent()->SetRelativeLocationAndRotation(Offset.GetTranslation(), Offset.Rotator());
	}
}

URPGWeaponActionProfile* ARPGPlayerWeapon::GetActionProfile()
{
	if (!bResolvedActionProfile)
	{
		bResolvedActionProfile = true;
		const FSoftObjectPath Path(OptionalActionProfilePath);
		if (Path.IsValid() && FPackageName::DoesPackageExist(Path.GetLongPackageName()))
			ActionProfile = Cast<URPGWeaponActionProfile>(Path.TryLoad());
	}
	return ActionProfile;
}
