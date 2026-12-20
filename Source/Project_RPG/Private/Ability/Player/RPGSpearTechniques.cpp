#include "Ability/Player/RPGSpearTechniques.h"

#include "Ability/Player/RPGSpearCombat.h"
#include "Ability/Skill/RPGSpearClassSkillAbility.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearTechniques)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearAdvance, "Player.Ability.Attack.SpearShield.Advance");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearFlurry, "Player.Ability.Attack.SpearShield.Flurry");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearBarrier, "Player.Ability.Attack.SpearShield.Barrier");

	// Attack drives automatic draw. Skill keeps class techniques subject to silence.
	FGameplayTagContainer SpearTechniqueTags(FGameplayTag Action)
	{
		FGameplayTagContainer Tags(Action);
		Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill")));
		return Tags;
	}
}

URPGSpearAdvanceAbility::URPGSpearAdvanceAbility()
{
	SetAssetTags(SpearTechniqueTags(TAG_SpearAdvance));
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldAdvance");
	DamageScale = 2.f;
	CooldownSeconds = 5.f;
}

bool URPGSpearAdvanceAbility::CanStart(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage) const
{
	return RPGSpearCombat::CanAdvance(Info, Montage);
}

bool RPGSpearCombat::CanAdvance(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage)
{
	const auto* Character = Cast<ACharacter>(Info.AvatarActor.Get());
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	// The retargeted montage supplies the displacement. CharacterMovement sweeps it on both peers.
	return Movement && Movement->IsMovingOnGround() && !Movement->HasRootMotionSources()
		&& !Character->IsPlayingRootMotion() && !RPGAdditionalDebuff::IsRooted(Character)
		&& Montage.HasRootMotion() && Montage.SlotAnimTracks.Num() == 1
		&& Montage.SlotAnimTracks[0].SlotName == TEXT("FullBodySlot");
}

URPGSpearFlurryAbility::URPGSpearFlurryAbility()
{
	SetAssetTags(SpearTechniqueTags(TAG_SpearFlurry));
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldFlurry");
	Strikes = 2;
	LegacyMaximumTargetsPerDamageEvent = 4;
	CooldownSeconds = 6.f;
}

URPGSpearBarrierAbility::URPGSpearBarrierAbility()
{
	SetAssetTags(SpearTechniqueTags(TAG_SpearBarrier));
	ActivationOwnedTags.AddTag(RPGGameplayTags::Player_Status_Blocking);
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldBarrier");
	bTimedDefense = true;
	Strikes = 0;
	CooldownSeconds = 10.f;
}

bool URPGSpearBarrierAbility::BlockImpact(UAbilitySystemComponent& ASC, float Position)
{
	return RPGSpearCombat::IsBarrierWindow(Position);
}

bool RPGSpearCombat::IsBarrierWindow(float Position)
{
	return Position >= 0.f && Position < URPGSpearBarrierAbility::DurationSeconds;
}

bool URPGSpearBarrierAbility::TryProtectAlly(APawn& Attacker, APawn& Ally, const AActor* Projectile)
{
	UWorld* World = Ally.GetWorld();
	if (!World || !Ally.HasAuthority() || !Attacker.HasAuthority() || IsDungeonGameplayRevoked(&Ally)
		|| !URPGCombatFunctionLibrary::IsTargetPawnHostile(&Attacker, &Ally)) return false;

	// Resolve protection at impact so leaving the formation, interrupting or swapping weapons
	// cannot leave a stale invulnerability effect on another player's ASC.
	for (TActorIterator<ARPGPlayer> It(World); It; ++It)
	{
		auto* Knight = *It;
		if (Knight == &Ally || !IsValid(Knight)) continue;
		const auto* ASC = Knight->GetRPGAbilitySystemComponent();
		auto* Ability = ASC ? ASC->GetAnimatingAbility() : nullptr;
		auto* Barrier = Cast<URPGSpearBarrierAbility>(Ability);
		auto* ClassSkill = Cast<URPGSpearClassSkillAbility>(Ability);
		if ((!Barrier && (!ClassSkill || !ClassSkill->IsBarrier())) || URPGCombatFunctionLibrary::IsTargetPawnHostile(Knight, &Ally)) continue;
		const FVector Local = Knight->GetActorTransform().InverseTransformPositionNoScale(Ally.GetActorLocation());
		if (Local.ContainsNaN() || Local.X > Front || Local.X < Rear
			|| FMath::Abs(Local.Y) > HalfWidth || FMath::Abs(Local.Z) > 120.f) continue;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SpearBarrier), false, Knight);
		Params.AddIgnoredActor(&Ally);
		if (World->LineTraceTestByChannel(Knight->GetActorLocation(), Ally.GetActorLocation(), ECC_Visibility, Params)) continue;
		const AActor& Threat = Projectile ? *Projectile : Attacker;
		if (Barrier ? Barrier->TryInterceptImpact(Attacker, *Knight, Threat)
			: ClassSkill->TryInterceptImpact(Attacker, *Knight, Threat)) return true;
	}
	return false;
}
