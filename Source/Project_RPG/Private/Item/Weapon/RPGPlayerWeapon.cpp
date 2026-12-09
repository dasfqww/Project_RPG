// Fill out your copyright notice in the Description page of Project Settings.


#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "Misc/PackageName.h"

void ARPGPlayerWeapon::AssignGrantedAbilitySpecHandles(const TArray<FGameplayAbilitySpecHandle>& InSpecHandles)
{
	GrantedAbilitySpecHandles = InSpecHandles;
}

TArray<FGameplayAbilitySpecHandle> ARPGPlayerWeapon::GetGrantedAbilitySpecHandles() const
{
	return GrantedAbilitySpecHandles;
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
