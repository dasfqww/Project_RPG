#include "Ability/Skill/RPGBowSnareTrapAbility.h"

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
#include "Item/RPGBowSnareTrap.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowSnareTrapAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BowSnareTrap, "Player.Ability.Skill.Bow.SnareTrap");
	const FName ReleaseName(TEXT("BowSnareTrapRelease"));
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

URPGBowSnareTrapAbility::URPGBowSnareTrapAbility()
{
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_BowSnareTrap);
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

ARPGPlayerWeapon* URPGBowSnareTrapAbility::ResolveBow(const FGameplayAbilityActorInfo* Info)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	auto* Weapon = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
	return IsValid(Weapon) && Weapon->GetOwner() == Avatar && Weapon->GetWeaponType() == ERPGGladiatorWeaponType::Bow
		? Weapon : nullptr;
}

bool URPGBowSnareTrapAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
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

bool URPGBowSnareTrapAbility::PlaySkillMontage(FName StartSection)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Bow = ResolveBow(Info);
	const auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Living(Info) || !Bow || !Movement || !Movement->IsMovingOnGround()
		|| Movement->HasRootMotionSources() || Character->IsPlayingRootMotion() || !ValidMontage(ActiveSkillSpec.Montage)) return false;
	CastBow = Bow;
	bReleaseConsumed = false;
	PlacedThisCast.Reset();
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

bool URPGBowSnareTrapAbility::HasCurrentCast() const
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return IsActive() && !bIsAbilityEnding && bSkillCommitted && Living(Info) && IsValid(Pawn)
		&& Pawn->HasAuthority() && ASC && CastBow.IsValid() && ResolveBow(Info) == CastBow.Get()
		&& CastEquipmentEffectLifetime.IsCurrent(Pawn, Pawn) && SkillDefinition
		&& RPGClassSkillEligibility::CanActivate(Pawn, SkillDefinition->SkillTag, SkillDefinition, GetClass(), CurrentSpecHandle);
}

void URPGBowSnareTrapAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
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

	auto* Character = Cast<ACharacter>(Pawn);
	auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor()) return;
	const float Amount = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	if (!ActiveSkillSpec.SecurityProfile.IsValid() || !FMath::IsFinite(Amount) || Amount <= 0.f
		|| Amount > ActiveSkillSpec.SecurityProfile.MaximumDamagePerHit || !ActiveSkillSpec.AdditionalDebuffs.IsValid()) return;
	auto Damage = MakeOutgoingGameplayEffectSpec(DamageEffectClass, 1.f);
	if (!Damage.IsValid()) return;
	Damage.Data->SetSetByCallerMagnitude(RPGGameplayTags::Shared_SetByCaller_BaseDamage, Amount);
	const auto& Floor = Movement->CurrentFloor.HitResult;
	const FTransform Transform(FQuat::FindBetweenNormals(FVector::UpVector, Floor.ImpactNormal),
		Floor.ImpactPoint + FVector(0,0,3));
	auto* Trap = Pawn->GetWorld()->SpawnActorDeferred<ARPGBowSnareTrap>(ARPGBowSnareTrap::StaticClass(),
		Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Trap) return;
	if (auto* Previous = LastTrap.Get()) Previous->Destroy();
	LastTrap = Trap;
	PlacedThisCast = Trap;
	Trap->Initialize(*this, *CastBow.Get(), CurrentSpecHandle, Damage, ActiveSkillSpec.SecurityProfile, ActiveSkillSpec.AdditionalDebuffs);
	Trap->FinishSpawning(Transform);
}

void URPGBowSnareTrapAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ReleaseAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	ReleaseAnim.Reset();
	ReleaseMontageInstanceId = INDEX_NONE;
	CastBow.Reset();
	bReleaseConsumed = true;
	const auto Placed = PlacedThisCast;
	PlacedThisCast.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
	if (bCancelled && Placed.IsValid()) Placed->Destroy();
}
