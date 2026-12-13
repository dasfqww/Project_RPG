#include "Ability/Player/RPGSpearThrustAbility.h"

#include "NativeGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearThrustAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearThrust, "Player.Ability.Attack.Light.SpearShield");
}

URPGSpearThrustAbility::URPGSpearThrustAbility()
{
	SetAssetTags(FGameplayTagContainer(TAG_SpearThrust));
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Attack/AM_SpearShieldBasicThrust");
}
