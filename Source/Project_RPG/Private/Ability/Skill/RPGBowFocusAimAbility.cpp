#include "Ability/Skill/RPGBowFocusAimAbility.h"

#include "Ability/Skill/RPGBowPiercingShotAbility.h"
#include "Ability/Player/RPGWeaponMontageSource.h"
#include "Engine/GameInstance.h"
#include "PlayerClass/RPGPlayerClassLoader.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/PackageName.h"
#include "NativeGameplayTags.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGAbilityTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowFocusAimAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Aiming, "Player.Status.Identity.Bow.Aiming");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Ready, "Player.Status.Identity.Bow.Aiming.Ready");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FocusAction, "Player.Ability.Attack.Bow.FocusAim");
	constexpr double AimSeconds = 1.0;
	constexpr double ReadySeconds = 6.0;
	constexpr float BreakDistance = 75.f;
	constexpr float PrecisionMultiplier = 1.5f;

	const FSoftObjectPath& FocusPosePath()
	{
		static const auto Path = IRPGWeaponMontageSource::PathForPackage(TEXT("/Game/LocalRPGAnimations/Bow/Aim/AM_BowFocusAim"));
		return Path;
	}

	ARPGPlayerWeapon* EligibleBow(const FGameplayAbilityActorInfo* Info, FGameplayAbilitySpecHandle Handle)
	{
		auto* Character = Info ? Cast<ACharacter>(Info->AvatarActor.Get()) : nullptr;
		auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
		const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
		if (!IsValid(Character) || !Stats || ASC->GetAvatarActor() != Character
			|| !FMath::IsFinite(Stats->GetCurrentHealth()) || Stats->GetCurrentHealth() <= 0.f
			|| IsDungeonGameplayRevoked(Character) || RPGCombatControl::IsActionBlocked(Character)
			|| !Character->GetCharacterMovement()->IsMovingOnGround()
			|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)
			|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Player_Status_Rolling)
			|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Player_Status_Blocking)
			|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Player_Status_Charging)) return nullptr;
		const auto* Growth = Character->FindComponentByClass<URPGPlayerSkillComponent>();
		const auto* Definition = Growth ? Growth->GetPlayerClassDefinition() : nullptr;
		const auto* ClassOwner = Character->FindComponentByClass<URPGPlayerClassComponent>();
		if (!Definition || Definition->IdentityAbility != URPGBowFocusAimAbility::StaticClass()
			|| !Growth->IsClassIdentityUnlocked() || !ClassOwner
			|| !ClassOwner->CanUseAbilitySpec(Handle, URPGBowFocusAimAbility::StaticClass())) return nullptr;
		const auto* Equipment = Character->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
		FRPGEquipmentSnapshot Snapshot;
		auto* Bow = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
			? Cast<ARPGPlayerWeapon>(Snapshot.EquippedActor) : nullptr;
		return IsValid(Bow) && Bow->GetOwner() == Character && Bow->GetWeaponType() == ERPGGladiatorWeaponType::Bow ? Bow : nullptr;
	}
}

URPGBowFocusStateEffect::URPGBowFocusStateEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

URPGBowFocusAimAbility::URPGBowFocusAimAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnlyTermination;
	FGameplayTagContainer Tags;
	Tags.AddTag(RPGGameplayTags::Player_Ability_IdentitySkill);
	Tags.AddTag(TAG_FocusAction); // The equipped weapon's normal combat presentation draws the bow.
	SetAssetTags(Tags);
}

bool URPGBowFocusAimAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* Relevant) const
{
	if (bClosing || !EligibleBow(Info, Handle) || !Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, Relevant)) return false;
	// Starting an aim montage must not interrupt another ability's cast.
	auto* ASC = Info->AbilitySystemComponent.Get();
	if (ASC->GetAnimatingAbility() && ASC->GetCurrentMontage()) return false;
	for (const auto& Spec : ASC->GetActivatableAbilities())
		if (Spec.Handle != Handle && Spec.IsActive() && URPGPlayerWeaponLoadoutComponent::IsAttackAbility(Spec.Ability)) return false;
	return true;
}

bool URPGBowFocusAimAbility::GrantMarker(FGameplayTag Tag, FActiveGameplayEffectHandle& Destination)
{
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	const auto Execution = GetCombatExecutionId();
	const auto Spec = MakeOutgoingGameplayEffectSpec(URPGBowFocusStateEffect::StaticClass(), 1.f);
	if (!ASC || !Spec.IsValid()) return false;
	Spec.Data->DynamicGrantedTags.AddTag(Tag);
	const auto Applied = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
	if (!Applied.IsValid()) return false;
	// A synchronous tag/effect callback may revoke this activation during apply.
	if (!IsActive() || bClosing || GetCombatExecutionId() != Execution)
	{
		ASC->RemoveActiveGameplayEffect(Applied);
		return false;
	}
	Destination = Applied;
	return true;
}

void URPGBowFocusAimAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	auto* Bow = EligibleBow(Info, Handle);
	if (!Info || !Info->IsNetAuthority() || !Bow || !CommitAbility(Handle, Info, Activation))
	{
		Finish(true);
		return;
	}
	auto* Avatar = Info->AvatarActor.Get();
	auto* ASC = Info->AbilitySystemComponent.Get();
	const auto Execution = GetCombatExecutionId();
	FocusBow = Bow;
	StartLocation = Avatar->GetActorLocation();
	ReadyAt = GetWorld()->GetTimeSeconds() + AimSeconds;
	if (!GrantMarker(TAG_Aiming, AimingEffect))
	{
		if (GetCombatExecutionId() == Execution) Finish(true);
		return;
	}
	AbilityStarted = ASC->AbilityActivatedCallbacks.AddUObject(this, &ThisClass::OnAnotherAbilityStarted);
	GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this, &ThisClass::UpdateFocus, .05f, true);

	if (Info->GetAnimInstance())
	{
		auto* Montage = IRPGWeaponMontageSource::FindReadyMontage(FocusPosePath());
		if (Montage && IsActive() && GetCombatExecutionId() == Execution)
		{
			FocusMontage = Montage;
			ASC->PlayMontage(this, Activation, Montage, 1.f);
		}
	}
}

void URPGBowFocusAimAbility::OnGiveAbility(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec)
{
	// Existing class saves use the canonical identity tag. The shared controller sends the authored action's tag.
	if (Info && Info->IsNetAuthority() && Info->AbilitySystemComponent.IsValid()
		&& Spec.GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_IdentitySkill))
	{
		if (auto* Granted = Info->AbilitySystemComponent->FindAbilitySpecFromHandle(Spec.Handle))
			Granted->GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_MustBeHeld_Charge_IdentitySkill);
	}
	Super::OnGiveAbility(Info, Spec);
}

void URPGBowFocusAimAbility::OnAvatarSet(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec)
{
	Super::OnAvatarSet(Info, Spec);
	if (!IsInstantiated()) return;
	UnbindOwnerPose();
	// Identity is granted independently of weapon swaps. Only the server and the
	// spec owner need this optional pose. Its readiness never gates the aim bonus.
	const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	auto* Loader = Avatar ? UGameInstance::GetSubsystem<URPGPlayerClassLoader>(Avatar->GetGameInstance()) : nullptr;
	FocusPoseLease = Loader && FPackageName::DoesPackageExist(FocusPosePath().GetLongPackageName())
		? Loader->AcquireSkillAsset(FocusPosePath()) : nullptr;
	if (!Avatar || Info->IsNetAuthority() || !Info->AbilitySystemComponent.IsValid()) return;
	// GAS montage replication plays on simulated proxies. The owner mirrors the server's stance tag.
	auto* ASC = Info->AbilitySystemComponent.Get();
	OwnerPoseASC = ASC;
	OwnerPoseChanged = ASC->RegisterGameplayTagEvent(TAG_Aiming).AddUObject(this, &ThisClass::OnOwnerAimChanged);
	OnOwnerAimChanged(TAG_Aiming, ASC->GetTagCount(TAG_Aiming));
}

void URPGBowFocusAimAbility::OnOwnerAimChanged(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount == 0)
	{
		auto* Anim = OwnerPoseAnim.Get();
		auto* Montage = OwnerPoseMontage.Get();
		if (Anim && Montage && Anim->Montage_IsPlaying(Montage))
			Anim->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
		OwnerPoseAnim.Reset();
		OwnerPoseMontage.Reset();
		return;
	}
	const auto* ASC = OwnerPoseASC.Get();
	const auto* Info = ASC ? ASC->AbilityActorInfo.Get() : nullptr;
	auto* Anim = Info && Info->IsLocallyControlled() ? Info->GetAnimInstance() : nullptr;
	if (!Anim || (ASC->GetAnimatingAbility() && ASC->GetCurrentMontage())) return;
	auto* Montage = IRPGWeaponMontageSource::FindReadyMontage(FocusPosePath());
	if (Montage && Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
	{
		OwnerPoseAnim = Anim;
		OwnerPoseMontage = Montage;
	}
}

void URPGBowFocusAimAbility::UnbindOwnerPose()
{
	if (auto* ASC = OwnerPoseASC.Get())
		ASC->RegisterGameplayTagEvent(TAG_Aiming).Remove(OwnerPoseChanged);
	OnOwnerAimChanged(TAG_Aiming, 0);
	OwnerPoseChanged.Reset();
	OwnerPoseASC.Reset();
}

void URPGBowFocusAimAbility::OnRemoveAbility(const FGameplayAbilityActorInfo* Info, const FGameplayAbilitySpec& Spec)
{
	if (IsInstantiated())
	{
		UnbindOwnerPose();
		FocusPoseLease.Reset();
	}
	Super::OnRemoveAbility(Info, Spec);
}

bool URPGBowFocusAimAbility::HasCurrentAim() const
{
	auto* Avatar = GetAvatarActorFromActorInfo();
	if (!IsActive() || bClosing || !FocusBow.IsValid() || !CombatExecutionLifetime.IsCurrent(Avatar, Avatar)
		|| EligibleBow(CurrentActorInfo, CurrentSpecHandle) != FocusBow.Get()) return false;
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	return ASC->GetActiveGameplayEffect(AimingEffect)
		&& FVector::DistSquared(Avatar->GetActorLocation(), StartLocation) < FMath::Square(BreakDistance)
		&& GetWorld()->GetTimeSeconds() < ReadyAt + ReadySeconds;
}

void URPGBowFocusAimAbility::UpdateFocus()
{
	if (!HasCurrentAim()) { Finish(true); return; }
	if (GetWorld()->GetTimeSeconds() >= ReadyAt && !ReadyEffect.IsValid())
	{
		const auto Execution = GetCombatExecutionId();
		if (!GrantMarker(TAG_Ready, ReadyEffect) && GetCombatExecutionId() == Execution) Finish(true);
	}
}

bool URPGBowFocusAimAbility::CommitClassSkill(URPGGameplayAbility_SkillContainer& Skill,
	float& DamageMultiplier, bool& bSuppressGain) const
{
	DamageMultiplier = 1.f;
	bSuppressGain = false;
	auto* ASC = Skill.GetAbilitySystemComponentFromActorInfo();
	auto* Avatar = Skill.GetAvatarActorFromActorInfo();
	if (!IsValid(Avatar) || !Avatar->HasAuthority() || !ASC || !Skill.IsA<URPGBowPiercingShotAbility>()) return true;
	auto* Spec = ASC->FindAbilitySpecFromClass(StaticClass());
	auto* Focus = Spec ? Cast<URPGBowFocusAimAbility>(Spec->GetPrimaryInstance()) : nullptr;
	if (!Focus || !Focus->IsActive() || Focus->bClosing) return true;
	const bool bReady = Focus->HasCurrentAim() && ASC->GetActiveGameplayEffect(Focus->ReadyEffect);
	if (bReady) DamageMultiplier = PrecisionMultiplier;
	Focus->Finish(!bReady);
	return true;
}

void URPGBowFocusAimAbility::OnAnotherAbilityStarted(UGameplayAbility* Other)
{
	if (Other != this && URPGPlayerWeaponLoadoutComponent::IsAttackAbility(Other)
		&& !Other->IsA<URPGBowPiercingShotAbility>()) Finish(true);
}

void URPGBowFocusAimAbility::OnCombatContextChanged(AActor&, UAbilitySystemComponent&, ERPGClassCombatChange)
{
	Finish(true);
}

void URPGBowFocusAimAbility::Finish(bool bCancelled)
{
	if (IsActive() && !bClosing) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bCancelled);
}

void URPGBowFocusAimAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info) || bClosing) return;
	TGuardValue<bool> Guard(bClosing, true);
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
	if (ASC)
	{
		ASC->AbilityActivatedCallbacks.Remove(AbilityStarted);
		if (FocusMontage.IsValid() && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == FocusMontage.Get())
			ASC->CurrentMontageStop();
		if (ReadyEffect.IsValid()) ASC->RemoveActiveGameplayEffect(ReadyEffect);
		if (AimingEffect.IsValid()) ASC->RemoveActiveGameplayEffect(AimingEffect);
	}
	ReadyEffect.Invalidate();
	AimingEffect.Invalidate();
	AbilityStarted.Reset();
	FocusBow.Reset();
	FocusMontage.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}

void URPGBowFocusAimAbility::ReadIdentityStats(const UAbilitySystemComponent& ASC, FText& Title,
	TArray<FRPGIdentityStatRow>& Rows) const
{
	Title = NSLOCTEXT("RPGBowFocus", "Title", "집중 조준");
	const FText State = ASC.HasMatchingGameplayTag(TAG_Ready) ? NSLOCTEXT("RPGBowFocus", "Ready", "집중 완료")
		: ASC.HasMatchingGameplayTag(TAG_Aiming) ? NSLOCTEXT("RPGBowFocus", "Aiming", "조준 중")
		: NSLOCTEXT("RPGBowFocus", "Idle", "대기");
	Rows.Add({NSLOCTEXT("RPGBowFocus", "State", "상태"), State, {}});
	Rows.Add({NSLOCTEXT("RPGBowFocus", "Bonus", "관통 사격 피해 증가"),
		FText::AsPercent(PrecisionMultiplier - 1.f), NSLOCTEXT("RPGBowFocus", "Tip", "1초 동안 조준하면 다음 관통 사격이 강화됩니다.")});
}
