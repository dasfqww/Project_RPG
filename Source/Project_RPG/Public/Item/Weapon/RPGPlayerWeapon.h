// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Item/Weapon/RPGWeaponBase.h"
#include "Type/RPGStructTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "RPGPlayerWeapon.generated.h"

/**
 * 
 */
class URPGWeaponActionProfile;
class USkeletalMeshComponent;

UCLASS()
class PROJECT_RPG_API ARPGPlayerWeapon : public ARPGWeaponBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData")
		FRPGPlayerWeaponData PlayerWeaponData;

	UFUNCTION(BlueprintCallable)
		void AssignGrantedAbilitySpecHandles(const TArray<FGameplayAbilitySpecHandle>& InSpecHandles);

	UFUNCTION(BlueprintPure)
		TArray<FGameplayAbilitySpecHandle> GetGrantedAbilitySpecHandles() const;

private:
	TArray<FGameplayAbilitySpecHandle> GrantedAbilitySpecHandles;

public:

	/** Per-family cosmetic attachment. Existing weapon assets retain the original sockets. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData|Presentation")
	FName DrawnPresentationSocket = TEXT("WeaponHandSocket");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData|Presentation")
	FName StowedPresentationSocket = TEXT("WeaponBackSocket");

	/** Translation/rotation only; authored actor scale remains unchanged. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData|Presentation")
	FTransform DrawnPresentationOffset = FTransform::Identity;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData|Presentation")
	FTransform StowedPresentationOffset = FTransform::Identity;

	/** Optional licensed action profile, resolved and retained on the game thread. */
	UPROPERTY(EditDefaultsOnly, Category = "WeaponData|Presentation")
	FString OptionalActionProfilePath;
	URPGWeaponActionProfile* GetActionProfile();

	virtual void ApplyCarryAttachment(USkeletalMeshComponent& Mesh, bool bDrawn);

	/** Opt out for another family until it has its own authored stow montage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData|Presentation")
	bool bUseLegacyStowMontage = true;


private:
	UPROPERTY(Transient) TObjectPtr<URPGWeaponActionProfile> ActionProfile;
	bool bResolvedActionProfile = false;
};
