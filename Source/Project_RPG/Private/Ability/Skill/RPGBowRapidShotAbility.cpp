#include "Ability/Skill/RPGBowRapidShotAbility.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/RPGBowRapidArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowRapidShotAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BowRapidShot, "Player.Ability.Skill.Bow.RapidShot");
	const FName ReleaseNames[] = { TEXT("BowRapidShotRelease1"), TEXT("BowRapidShotRelease2"), TEXT("BowRapidShotRelease3") };
	constexpr int32 ShotCount = UE_ARRAY_COUNT(ReleaseNames);
	const FName SlotName(TEXT("UpperBodySlot"));
	int32 FindRelease(FName Name)
	{
		for (int32 I = 0; I < ShotCount; ++I)
			if (Name == ReleaseNames[I]) return I;
		return INDEX_NONE;
	}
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
		if (!Montage || Montage->HasRootMotion() || Montage->SlotAnimTracks.Num() != 1
			|| Montage->SlotAnimTracks[0].SlotName != SlotName) return false;
		// Unique, strictly ordered branching-point cues; reject malformed definitions.
		float LastTime = 0.f;
		int32 Expected = 0;
		for (const auto& Event : Montage->Notifies)
		{
			const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
			const int32 Index = Notify ? FindRelease(FName(Notify->GetNotifyName_Implementation())) : INDEX_NONE;
			if (Index == INDEX_NONE) continue;
			const float Time = Event.GetTriggerTime();
			if (Index != Expected || Time <= LastTime || Time >= Montage->GetPlayLength()) return false;
			LastTime = Time;
			++Expected;
		}
		return Expected == ShotCount;
	}
}

URPGBowRapidShotAbility::URPGBowRapidShotAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_BowRapidShot);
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

ARPGPlayerWeapon* URPGBowRapidShotAbility::ResolveBow(const FGameplayAbilityActorInfo* Info)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	auto* Weapon = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
	return IsValid(Weapon) && Weapon->GetOwner() == Avatar && Weapon->GetWeaponType() == ERPGGladiatorWeaponType::Bow
		? Weapon : nullptr;
}

bool URPGBowRapidShotAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	return Living(Info) && Movement && Movement->IsMovingOnGround()
		&& !Movement->HasRootMotionSources() && !Character->IsPlayingRootMotion()
		&& ResolveBow(Info)
		&& SkillDefinition && ValidMontage(SkillDefinition->SkillMontage)
		&& Info->GetAnimInstance() && DamageEffectClass
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

bool URPGBowRapidShotAbility::PlaySkillMontage(FName StartSection)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Bow = ResolveBow(Info);
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Living(Info) || !Bow || !Movement || !Movement->IsMovingOnGround()
		|| Movement->HasRootMotionSources() || Character->IsPlayingRootMotion() || !ValidMontage(ActiveSkillSpec.Montage)) return false;
	CastBow = Bow;
	FiredShots = 0;
	ConsumedReleaseMask = 0;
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

bool URPGBowRapidShotAbility::HasCurrentCast() const
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return IsActive() && !bIsAbilityEnding && bSkillCommitted && Living(Info) && IsValid(Pawn)
		&& Pawn->HasAuthority() && ASC && CastBow.IsValid() && ResolveBow(Info) == CastBow.Get()
		&& CastEquipmentEffectLifetime.IsCurrent(Pawn, Pawn) && SkillDefinition
		&& RPGClassSkillEligibility::CanActivate(Pawn, SkillDefinition->SkillTag, SkillDefinition, GetClass(), CurrentSpecHandle);
}

void URPGBowRapidShotAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Anim = ReleaseAnim.Get();
	const auto* Instance = Anim && ReleaseMontageInstanceId != INDEX_NONE
		? Anim->GetMontageInstanceForID(ReleaseMontageInstanceId) : nullptr;
	const int32 Index = FindRelease(NotifyName);
	if (Index == INDEX_NONE || (ConsumedReleaseMask & (1u << Index)) || !HasCurrentCast() || !ASC
		|| ASC->GetAnimatingAbility() != this || !Anim || !Instance || !Instance->IsPlaying()
		|| !IsValid(Payload.SkelMeshComponent) || Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()
		|| Payload.SkelMeshComponent->GetAnimInstance() != Anim || Payload.SequenceAsset != ActiveSkillSpec.Montage
		|| Payload.MontageInstanceID != ReleaseMontageInstanceId || !ActiveTargetResult.bIsValid) return;
	ConsumedReleaseMask |= 1u << Index;

	const FVector Aim = ActiveTargetResult.AimDirection.GetSafeNormal2D();
	if (Aim.ContainsNaN() || Aim.IsNearlyZero()) return;
	const FTransform Transform(Aim.Rotation(), Pawn->GetActorLocation());
	auto* Arrow = Pawn->GetWorld()->SpawnActorDeferred<ARPGBowRapidArrowProjectile>(
		ARPGBowRapidArrowProjectile::StaticClass(), Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Arrow)) return;
	++FiredShots;
	ActiveArrows.Add(Arrow);
	Arrow->InitializeCast(*this, SkillDamageActivationSerial, *CastBow.Get());
	Arrow->FinishSpawning(Transform);
}

bool URPGBowRapidShotAbility::DidFireAllShots() const
{
	return FiredShots == ShotCount;
}

bool URPGBowRapidShotAbility::ApplyRapidHit(ARPGBowRapidArrowProjectile& Projectile, uint64 Serial,
	APawn* Target, const FHitResult& Hit)
{
	auto* Pawn = Cast<APawn>(GetSkillSourceActor());
	if (!HasCurrentCast() || Serial != SkillDamageActivationSerial || !ActiveArrows.Contains(&Projectile)
		|| !IsValid(Pawn) || Projectile.GetInstigator() != Pawn || !IsValid(Target) || Hit.GetActor() != Target
		|| !DamageEffectClass) return false;
	// Consume this arrow before callbacks can reenter. Misses and rejection cannot
	// grant another release or return the cast-wide damage budget.
	ActiveArrows.Remove(&Projectile);
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;
	const auto Profile = ActiveSkillSpec.SecurityProfile;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	if (!Profile.IsValid() || ServerAppliedHitCount >= FMath::Min(ShotCount, Profile.MaximumHitsPerActivation)
		|| !FMath::IsFinite(Damage) || Damage <= 0.f || Damage > Profile.MaximumDamagePerHit) return false;
	++ServerAppliedHitCount;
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

void URPGBowRapidShotAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ReleaseAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	ReleaseAnim.Reset();
	ReleaseMontageInstanceId = INDEX_NONE;
	CastBow.Reset();
	ConsumedReleaseMask = 0xff;
	const auto Arrows = MoveTemp(ActiveArrows);
	ActiveArrows.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
	for (const auto& Arrow : Arrows)
		if (auto* Projectile = Arrow.Get()) Projectile->Destroy();
}
