#pragma once
#include "Engine/DataAsset.h"
#include "RPGWeaponActionProfile.generated.h"

class UAnimMontage;
class UAnimSequence;

/** Authored per-family actions. Only presentation uses this data; capsule movement stays on CharacterMovement. */
UCLASS()
class PROJECT_RPG_API URPGWeaponActionProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, Category="Actions") TObjectPtr<UAnimMontage> Draw;
	UPROPERTY(EditDefaultsOnly, Category="Actions") TObjectPtr<UAnimMontage> Stow;
	UPROPERTY(EditDefaultsOnly, Category="Actions") TObjectPtr<UAnimMontage> Roll;
	/** Indexed by ERPGUnarmedJumpPhase: idle/moving takeoff, air, idle/walk/run landing. */
	UPROPERTY(EditDefaultsOnly, Category="Actions") TArray<TObjectPtr<UAnimSequence>> JumpClips;
};
