#include "Ability/Skill/RPGEquippedClassSkillAbility.h"

#include "Ability/RPGBossGrabAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "Progression/RPGIntroRescue.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Skill/RPGClassSkillEligibility.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "Skill/RPGSkillDefinition.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGEquippedClassSkillAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AdvanceSkill, "Player.Ability.Skill.SpearShield.Advance");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CounterSkill, "Player.Ability.Skill.SpearShield.Counter");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FlurrySkill, "Player.Ability.Skill.SpearShield.Flurry");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BarrierSkill, "Player.Ability.Skill.SpearShield.Barrier");

	ARPGPlayerWeapon* EquippedClassWeapon(const FGameplayAbilityActorInfo* Info)
	{
		auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
		auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
		const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
		if (!IsValid(Pawn) || !Stats || ASC->GetAvatarActor() != Pawn || IsDungeonGameplayRevoked(Pawn)
			|| !FMath::IsFinite(Stats->GetCurrentHealth()) || Stats->GetCurrentHealth() <= 0.f
			|| RPGPlayerSpeed::AttackScale(*Stats) <= 0.f || RPGCombatControl::IsActionBlocked(Pawn)) return nullptr;
		const auto* Equipment = Pawn->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
		FRPGEquipmentSnapshot Snapshot;
		auto* Weapon = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
			? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
		return IsValid(Weapon) && Weapon->GetOwner() == Pawn ? Weapon : nullptr;
	}
}

URPGEquippedClassSkillAbility::URPGEquippedClassSkillAbility()
{
	SetAssetTags(FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill"))));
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

bool URPGEquippedClassSkillAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* Info, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	auto* Weapon = EquippedClassWeapon(Info);
	return Weapon && SkillDefinition && SkillDefinition->SkillMontage && Info->GetAnimInstance() && DamageEffectClass
		&& CanStartClassSkill(*Info, *Weapon, *SkillDefinition->SkillMontage)
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

bool URPGEquippedClassSkillAbility::PlaySkillMontage(FName StartSection)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Weapon = EquippedClassWeapon(Info);
	auto* Montage = ActiveSkillSpec.Montage.Get();
	if (!Weapon || !Montage || !SkillDefinition || Montage != SkillDefinition->SkillMontage
		|| ActiveSkillSpec.SkillTag != SkillDefinition->SkillTag || !CanStartClassSkill(*Info, *Weapon, *Montage))
		return false;

	// Spear intercept windows use authored montage seconds.
	if (Weapon->GetWeaponType() == ERPGGladiatorWeaponType::SpearShield) AttackSpeed = 1.f;
	CastWeapon = Weapon;
	const uint64 Serial = SkillDamageActivationSerial;
	if (!Super::PlaySkillMontage(StartSection) || !IsActive() || Serial != SkillDamageActivationSerial) return false;
	auto* Anim = Info->GetAnimInstance();
	const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!Instance || !Info->AbilitySystemComponent.IsValid() || Info->AbilitySystemComponent->GetAnimatingAbility() != this)
		return false;
	CastAnim = Anim;
	MontageInstanceId = Instance->GetInstanceID();
	if (Info->IsNetAuthority())
		Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleClassNotify);
	bStartedClassMontage = true;
	OnClassMontageStarted();
	return IsActive() && Serial == SkillDamageActivationSerial;
}

APawn* URPGEquippedClassSkillAbility::GetClassCaster() const
{
	const auto* Info = GetCurrentActorInfo();
	return Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
}

ARPGPlayerWeapon* URPGEquippedClassSkillAbility::GetCastWeapon() const
{
	return CastWeapon.Get();
}

FGameplayTag URPGEquippedClassSkillAbility::GetCastSkillTag() const
{
	return ActiveSkillSpec.SkillTag;
}

float URPGEquippedClassSkillAbility::GetClassMontagePosition() const
{
	const auto* Anim = CastAnim.Get();
	const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveSkillSpec.Montage) : nullptr;
	return Instance && Instance->GetInstanceID() == MontageInstanceId ? Instance->GetPosition() : -1.f;
}

bool URPGEquippedClassSkillAbility::IsClassCastCurrent() const
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = GetClassCaster();
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return bStartedClassMontage && IsActive() && !bIsAbilityEnding && bSkillCommitted
		&& IsValid(Pawn) && Pawn->HasAuthority() && ASC && ASC->GetAnimatingAbility() == this
		&& CastAnim.IsValid() && CastAnim.Get() == Info->GetAnimInstance() && GetClassMontagePosition() >= 0.f
		&& CastWeapon.IsValid() && EquippedClassWeapon(Info) == CastWeapon.Get() && CastEquipmentEffectLifetime.IsCurrent(Pawn, Pawn)
		&& SkillDefinition && RPGClassSkillEligibility::CanActivate(Pawn, SkillDefinition->SkillTag, SkillDefinition, GetClass(), CurrentSpecHandle);
}

void URPGEquippedClassSkillAbility::HandleClassNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	if (!IsClassCastCurrent() || Payload.SequenceAsset != ActiveSkillSpec.Montage
		|| Payload.MontageInstanceID != MontageInstanceId || Payload.SkelMeshComponent != GetCurrentActorInfo()->SkeletalMeshComponent.Get())
		return;
	OnClassMontageNotify(NotifyName);
}

void URPGEquippedClassSkillAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = CastAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleClassNotify);
	if (bStartedClassMontage)
	{
		bStartedClassMontage = false;
		OnClassMontageEnding();
	}
	CastAnim.Reset();
	CastWeapon.Reset();
	MontageInstanceId = INDEX_NONE;
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}

void URPGEquippedClassSkillAbility::ConfirmIceSpearRescue(APawn* Source, APawn* Target, uint64 Serial,
	const FRPGApprovedHitContext& Lifetime, URPGCombatContributionComponent* Receiver, uint32 Generation)
{
	if (!IsValid(Receiver) || !IsClassCastCurrent() || GetClassCaster() != Source || Serial != SkillDamageActivationSerial
		|| GetCastSkillTag() != FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.IceSpear"))
		|| URPGBossGrabAbility::FindRescueMeter(Source, Target) != Receiver) return;
	FRPGCombatContributionAmounts Contribution;
	Contribution.Stagger = URPGBossGrabAbility::RescueStagger;
	Receiver->AcceptApprovedSkillHit(*this, Serial, Generation, Source, Lifetime, Contribution);
}

bool URPGEquippedClassSkillAbility::ApplyClassStrike(const FHitResult& Hit, float BaseDamage)
{
	auto* Pawn = GetClassCaster();
	auto* Target = Cast<APawn>(Hit.GetActor());
	if (!IsValid(Target) || !IsClassCastCurrent() || !DamageEffectClass) return false;
	const auto Profile = ActiveSkillSpec.SecurityProfile;
	const uint64 Serial = SkillDamageActivationSerial;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(BaseDamage, CommittedClassDamageMultiplier);
	if (ServerAppliedHitCount >= Profile.MaximumHitsPerActivation || !FMath::IsFinite(Damage)
		|| Damage <= 0.f || Damage > Profile.MaximumDamagePerHit) return false;
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return false;

	// Pin the receiver before damage. Both flurry strikes share one activation.
	const bool bContributes = ActiveSkillSpec.SkillTag == TAG_FlurrySkill
		|| ActiveSkillSpec.SkillTag == FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill.Elementalist.IceSpear"));
	const auto* Practice = bContributes && Target->IsA<ARPGIntroRescuePawn>()
		? Target->GetWorld()->GetAuthGameMode<ARPGIntroRescueGameMode>() : nullptr;
	const float Stagger = Practice ? Practice->GetPiercingPracticeStagger(Pawn, Target) : 0.f;
	const TWeakObjectPtr<URPGCombatContributionComponent> Receiver = Practice
		? (Stagger > 0.f ? Target->FindComponentByClass<URPGCombatContributionComponent>() : nullptr)
		: (ActiveSkillSpec.SkillTag == TAG_FlurrySkill ? URPGBossGrabAbility::FindRescueMeter(Pawn, Target) : nullptr);
	const uint32 Generation = Receiver.IsValid() ? Receiver->GetContributionState().Generation : 0;
	const FRPGApprovedHitContext Lifetime = Receiver.IsValid() ? FRPGApprovedHitContext(Pawn, Target) : FRPGApprovedHitContext();

	++ServerAppliedHitCount;
	FText Error;
	if (!ApplySkillDamageToServerHit(Pawn, Hit, DamageEffectClass, Damage, FGameplayTag(), Profile, Error)) return false;
	if (Receiver.IsValid() && Serial == SkillDamageActivationSerial && IsClassCastCurrent()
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
