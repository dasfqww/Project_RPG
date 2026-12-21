#include "Ability/Skill/RPGBowPiercingShotAbility.h"

#include "Ability/RPGBossGrabAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/RPGBowPiercingArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "Progression/RPGIntroRescue.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowPiercingShotAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BowPiercingShot, "Player.Ability.Skill.Bow.PiercingShot");
	const FName ReleaseName(TEXT("BowPiercingShotRelease"));
	constexpr int32 MaximumPiercingTargets = 3;
	const FName SlotName(TEXT("UpperBodySlot"));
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
		int32 Count = 0;
		for (const auto& Event : Montage->Notifies)
		{
			const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
			if (!Notify || FName(Notify->GetNotifyName_Implementation()) != ReleaseName) continue;
			const float Time = Event.GetTriggerTime();
			if (Time <= 0.f || Time >= Montage->GetPlayLength()) return false;
			++Count;
		}
		return Count == 1;
	}
}

URPGBowPiercingShotAbility::URPGBowPiercingShotAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_BowPiercingShot);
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

ARPGPlayerWeapon* URPGBowPiercingShotAbility::ResolveBow(const FGameplayAbilityActorInfo* Info)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	auto* Weapon = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
	return IsValid(Weapon) && Weapon->GetOwner() == Avatar && Weapon->GetWeaponType() == ERPGGladiatorWeaponType::Bow
		? Weapon : nullptr;
}

bool URPGBowPiercingShotAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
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

bool URPGBowPiercingShotAbility::PlaySkillMontage(FName StartSection)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Bow = ResolveBow(Info);
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Living(Info) || !Bow || !Movement || !Movement->IsMovingOnGround()
		|| Movement->HasRootMotionSources() || Character->IsPlayingRootMotion() || !ValidMontage(ActiveSkillSpec.Montage)) return false;
	CastBow = Bow;
	bReleaseConsumed = false;
	ContactedTargets.Reset();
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

bool URPGBowPiercingShotAbility::HasCurrentCast() const
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return IsActive() && !bIsAbilityEnding && bSkillCommitted && Living(Info) && IsValid(Pawn)
		&& Pawn->HasAuthority() && ASC && CastBow.IsValid() && ResolveBow(Info) == CastBow.Get()
		&& CastEquipmentEffectLifetime.IsCurrent(Pawn, Pawn) && SkillDefinition
		&& RPGClassSkillEligibility::CanActivate(Pawn, SkillDefinition->SkillTag, SkillDefinition, GetClass(), CurrentSpecHandle);
}

void URPGBowPiercingShotAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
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
	auto* Arrow = Pawn->GetWorld()->SpawnActorDeferred<ARPGBowPiercingArrowProjectile>(
		ARPGBowPiercingArrowProjectile::StaticClass(), Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Arrow)) return;
	ActiveArrow = Arrow;
	Arrow->InitializeCast(*this, SkillDamageActivationSerial, *CastBow.Get());
	Arrow->FinishSpawning(Transform);
}

bool URPGBowPiercingShotAbility::CanContinuePiercing(const ARPGBowPiercingArrowProjectile& Projectile, uint64 Serial) const
{
	const auto& Profile = ActiveSkillSpec.SecurityProfile;
	return HasCurrentCast() && Serial == SkillDamageActivationSerial && ActiveArrow.Get() == &Projectile
		&& Profile.IsValid() && ContactedTargets.Num() < FMath::Min3(MaximumPiercingTargets,
			Profile.MaximumTargetsPerQuery, Profile.MaximumHitsPerActivation);
}

bool URPGBowPiercingShotAbility::ApplyPiercingHit(ARPGBowPiercingArrowProjectile& Projectile, uint64 Serial,
	APawn* Target, const FHitResult& Hit)
{
	auto* Pawn = Cast<APawn>(GetSkillSourceActor());
	if (!CanContinuePiercing(Projectile, Serial)
		|| !IsValid(Pawn) || Projectile.GetInstigator() != Pawn || !IsValid(Target) || Hit.GetActor() != Target
		|| !DamageEffectClass || ContactedTargets.Contains(Target)) return false;
	// Consume distinct contacts before callbacks: rejected contacts cannot retry.
	ContactedTargets.Add(Target);
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;
	const auto Profile = ActiveSkillSpec.SecurityProfile;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	if (!FMath::IsFinite(Damage) || Damage <= 0.f || Damage > Profile.MaximumDamagePerHit) return false;
	// Damage callbacks can reset the practice target or end a grab.
	const auto* Practice = Target->IsA<ARPGIntroRescuePawn>() && ActiveSkillSpec.SkillTag == TAG_BowPiercingShot
		? Target->GetWorld()->GetAuthGameMode<ARPGIntroRescueGameMode>() : nullptr;
	const float Stagger = Practice ? Practice->GetPiercingPracticeStagger(Pawn, Target) : 0.f;
	const TWeakObjectPtr<URPGCombatContributionComponent> Receiver = Practice
		? (Stagger > 0.f ? Target->FindComponentByClass<URPGCombatContributionComponent>() : nullptr)
		: (ActiveSkillSpec.SkillTag == TAG_BowPiercingShot ? URPGBossGrabAbility::FindRescueMeter(Pawn, Target) : nullptr);
	const uint32 Generation = Receiver.IsValid() ? Receiver->GetContributionState().Generation : 0;
	const FRPGApprovedHitContext Lifetime = Receiver.IsValid() ? FRPGApprovedHitContext(Pawn, Target) : FRPGApprovedHitContext();
	++ServerAppliedHitCount;
	FText Error;
	if (!ApplySkillDamageToServerHit(Pawn, Hit, DamageEffectClass, Damage, FGameplayTag(), Profile, Error)) return false;
	if (Receiver.IsValid() && Serial == SkillDamageActivationSerial && HasCurrentCast()
		&& (Practice ? IsValid(Practice) && Practice->GetPiercingPracticeStagger(Pawn, Target) == Stagger
		             : URPGBossGrabAbility::FindRescueMeter(Pawn, Target) == Receiver.Get()))
	{
		FRPGCombatContributionAmounts Contribution;
		Contribution.Stagger = Practice ? Stagger : URPGBossGrabAbility::RescueStagger;
		Receiver->AcceptApprovedSkillHit(*this, Serial, Generation, Pawn, Lifetime, Contribution);
	}
	if (IsActive() && Serial == SkillDamageActivationSerial && !bClassHitNotified)
	{
		bClassHitNotified = true;
		if (const auto* Policy = Cast<IRPGClassSkillPolicy>(ActiveClassSkillPolicy))
			Policy->OnClassSkillHitConfirmed(*this);
	}
	return true;
}

void URPGBowPiercingShotAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ReleaseAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	ReleaseAnim.Reset();
	ReleaseMontageInstanceId = INDEX_NONE;
	CastBow.Reset();
	bReleaseConsumed = true;
	const auto Arrow = ActiveArrow;
	ActiveArrow.Reset();
	ContactedTargets.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
	if (auto* Projectile = Arrow.Get()) Projectile->Destroy();
}
