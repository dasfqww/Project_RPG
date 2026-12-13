#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RPGWeaponMontageSource.generated.h"

class UAnimMontage;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class URPGWeaponMontageSource : public UInterface
{
	GENERATED_BODY()
};

/** Optional locally installed animation. This is not a cook dependency. */
class PROJECT_RPG_API IRPGWeaponMontageSource
{
	GENERATED_BODY()
public:
	virtual FSoftObjectPath GetWeaponMontagePath() const = 0;

	static FSoftObjectPath PathForPackage(const FString& Package);
	static UAnimMontage* FindReadyMontage(const FSoftObjectPath& Path);
};
