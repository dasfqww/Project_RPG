#include "Ability/Skill/RPGBowRetreatShotAbility.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/RPGBowRetreatArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowRetreatShotAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BowRetreatShot, "Player.Ability.Skill.Bow.RetreatShot");
	const FName ReleaseName(TEXT("BowRetreatShotRelease"));
	const FName SlotName(TEXT("FullBodySlot"));
	bool Living(const FGameplayAbilityActorInfo* Info)
	{
		const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
		const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
		const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
		return IsValid(Avatar) && !IsDungeonGameplayRevoked(Avatar) && Stats
			&& FMath::IsFinite(Stats->GetCurrentHealth()) && Stats->GetCurrentHealth() > 0.f
			&& RPGPlayerSpeed::AttackScale(*Stats) > 0.f
			&& !RPGCombatControl::IsActionBlocked(Avatar);
	}
	bool ValidMontage(const UAnimMontage* Montage)
	{
		return Montage && Montage->HasRootMotion() && Montage->SlotAnimTracks.Num() == 1
			&& Montage->SlotAnimTracks[0].SlotName == SlotName;
	}
}

URPGBowRetreatShotAbility::URPGBowRetreatShotAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_BowRetreatShot);
	SetAssetTags(Tags);
	ActivationBlockedTags.AddTag(RPGGameplayTags::Shared_Status_Death);
	ActivationBlockedTags.AddTag(RPGGameplayTags::Player_Status_Rolling);
	ActivationBlockedTags.AddTag(RPGGameplayTags::Player_Status_Blocking);
	ActivationBlockedTags.AddTag(RPGGameplayTags::Player_Status_Charging);
	BlockAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack")));
	BlockAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill")));
	static ConstructorHelpers::FClassFinder<UGameplayEffect> Damage(
		TEXT("/Game/Blueprints/Character/Shared/GameplayEffect/GE_Shared_ApplyDamage"));
	DamageEffectClass = Damage.Class;
}

ARPGPlayerWeapon* URPGBowRetreatShotAbility::ResolveBow(const FGameplayAbilityActorInfo* Info)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	auto* Weapon = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
	return IsValid(Weapon) && Weapon->GetOwner() == Avatar && Weapon->GetWeaponType() == ERPGGladiatorWeaponType::Bow
		? Weapon : nullptr;
}

bool URPGBowRetreatShotAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	return Living(Info) && Movement && Movement->IsMovingOnGround()
		&& !Movement->HasRootMotionSources() && !Character->IsPlayingRootMotion()
		&& !RPGAdditionalDebuff::IsRooted(Character) && ResolveBow(Info)
		&& SkillDefinition && ValidMontage(SkillDefinition->SkillMontage)
		&& Info->GetAnimInstance() && DamageEffectClass
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

bool URPGBowRetreatShotAbility::PlaySkillMontage(FName StartSection)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Bow = ResolveBow(Info);
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Living(Info) || !Bow || !Movement || !Movement->IsMovingOnGround()
		|| RPGAdditionalDebuff::IsRooted(Character) || !ValidMontage(ActiveSkillSpec.Montage)) return false;
	CastBow = Bow;
	bReleaseConsumed = false;
	const uint64 Serial = SkillDamageActivationSerial;
	if (!Super::PlaySkillMontage(StartSection) || !IsActive() || Serial != SkillDamageActivationSerial) return false;
	if (Info->IsNetAuthority())
	{
		auto* Anim = Info->GetAnimInstance();
		const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveSkillSpec.Montage) : nullptr;
		if (!Instance) return false;
		ReleaseAnim = Anim;
		ReleaseMontageInstanceId = Instance->GetInstanceID();
		Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleRelease);
	}
	return true;
}

bool URPGBowRetreatShotAbility::HasCurrentCast() const
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return IsActive() && !bIsAbilityEnding && bSkillCommitted && Living(Info) && IsValid(Pawn)
		&& Pawn->HasAuthority() && ASC && CastBow.IsValid() && ResolveBow(Info) == CastBow.Get()
		&& CastEquipmentEffectLifetime.IsCurrent(Pawn, Pawn) && SkillDefinition
		&& RPGClassSkillEligibility::CanActivate(Pawn, SkillDefinition->SkillTag, SkillDefinition, GetClass(), CurrentSpecHandle);
}

void URPGBowRetreatShotAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Anim = ReleaseAnim.Get();
	const auto* Instance = Anim && ReleaseMontageInstanceId != INDEX_NONE
		? Anim->GetMontageInstanceForID(ReleaseMontageInstanceId) : nullptr;
	if (NotifyName != ReleaseName || bReleaseConsumed || !HasCurrentCast() || !ASC
		|| ASC->GetAnimatingAbility() != this || !Anim || !Instance || !Instance->IsPlaying()
		|| !IsValid(Payload.SkelMeshComponent) || Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()
		|| Payload.SkelMeshComponent->GetAnimInstance() != Anim || Payload.SequenceAsset != ActiveSkillSpec.Montage
		|| Payload.MontageInstanceID != ReleaseMontageInstanceId || !ActiveTargetResult.bIsValid) return;
	bReleaseConsumed = true;

	const FVector Aim = ActiveTargetResult.AimDirection.GetSafeNormal2D();
	if (Aim.ContainsNaN() || Aim.IsNearlyZero()) return;
	const FTransform Transform(Aim.Rotation(), Pawn->GetActorLocation());
	auto* Arrow = Pawn->GetWorld()->SpawnActorDeferred<ARPGBowRetreatArrowProjectile>(
		ARPGBowRetreatArrowProjectile::StaticClass(), Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Arrow)) return;
	ActiveArrow = Arrow;
	Arrow->InitializeCast(*this, SkillDamageActivationSerial, *CastBow.Get());
	Arrow->FinishSpawning(Transform);
}

bool URPGBowRetreatShotAbility::ApplyRetreatHit(const ARPGBowRetreatArrowProjectile& Projectile, uint64 Serial,
	APawn* Target, const FHitResult& Hit)
{
	auto* Pawn = Cast<APawn>(GetSkillSourceActor());
	if (!HasCurrentCast() || Serial != SkillDamageActivationSerial || ActiveArrow.Get() != &Projectile
		|| !IsValid(Pawn) || Projectile.GetInstigator() != Pawn || !IsValid(Target) || Hit.GetActor() != Target
		|| !DamageEffectClass) return false;
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;
	const auto Profile = ActiveSkillSpec.SecurityProfile;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	if (!Profile.IsValid() || !FMath::IsFinite(Damage) || Damage <= 0.f || Damage > Profile.MaximumDamagePerHit) return false;
	FText Error;
	if (!ApplySkillDamageToServerHit(Pawn, Hit, DamageEffectClass, Damage, FGameplayTag(), Profile, Error)) return false;
	if (IsActive() && Serial == SkillDamageActivationSerial && !bClassHitNotified)
	{
		bClassHitNotified = true;
		if (const auto* Policy = Cast<IRPGClassSkillPolicy>(ActiveClassSkillPolicy))
			Policy->OnClassSkillHitConfirmed(*this);
	}
	return true;
}

void URPGBowRetreatShotAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ReleaseAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	ReleaseAnim.Reset();
	ReleaseMontageInstanceId = INDEX_NONE;
	CastBow.Reset();
	bReleaseConsumed = true;
	const TWeakObjectPtr<ARPGBowRetreatArrowProjectile> Arrow = ActiveArrow;
	ActiveArrow.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
	if (auto* Projectile = Arrow.Get()) Projectile->Destroy();
}
