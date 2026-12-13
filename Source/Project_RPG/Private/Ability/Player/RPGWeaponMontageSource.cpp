#include "Ability/Player/RPGWeaponMontageSource.h"

#include "Animation/AnimMontage.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/PackageName.h"

FSoftObjectPath IRPGWeaponMontageSource::PathForPackage(const FString& Package)
{
	return Package.IsEmpty() ? FSoftObjectPath() : FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package));
}

UAnimMontage* IRPGWeaponMontageSource::FindReadyMontage(const FSoftObjectPath& Path)
{
	// A partially constructed object may already be visible to ResolveObject.
	if (!Path.IsValid() || !UAssetManager::GetStreamableManager().IsAsyncLoadComplete(Path)) return nullptr;
	auto* Montage = Cast<UAnimMontage>(Path.ResolveObject());
	return IsValid(Montage) && !Montage->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad) ? Montage : nullptr;
}
