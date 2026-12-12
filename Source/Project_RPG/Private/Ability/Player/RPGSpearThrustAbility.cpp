#include "Ability/Player/RPGSpearThrustAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/RPGSpearShieldWeapon.h"
#include "Misc/PackageName.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearThrustAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearThrust, "Player.Ability.Attack.Light.SpearShield");

	UAnimMontage* ResolveThrust()
	{
		const TCHAR* Package = TEXT("/Game/LocalRPGAnimations/SpearShield/Attack/AM_SpearShieldBasicThrust");
		return FPackageName::DoesPackageExist(Package)
			? LoadObject<UAnimMontage>(nullptr, *(FString(Package) + TEXT(".AM_SpearShieldBasicThrust"))) : nullptr;
	}

	ARPGSpearShieldWeapon* EquippedSpear(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
	{
		auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
		auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
		const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
		auto* Spear = Spec && !Spec->PendingRemove ? Cast<ARPGSpearShieldWeapon>(Spec->SourceObject.Get()) : nullptr;
		auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
		FRPGEquipmentSnapshot Snapshot;
		return IsValid(Spear) && Spear->GetOwner() == Avatar && Equipment
			&& Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
			&& Snapshot.EquippedActor == Spear ? Spear : nullptr;
	}
}

URPGSpearThrustAbility::URPGSpearThrustAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	SetAssetTags(FGameplayTagContainer(TAG_SpearThrust));
	bUseLegacyManualManaCost = false;
	EventTag = RPGGameplayTags::Shared_Event_Hit;
	LegacyMaximumTargetsPerDamageEvent = 1;
	LegacyServerDirectHitDistance = 300.f;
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

bool URPGSpearThrustAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	return Stats && FMath::IsFinite(Stats->GetCurrentHealth()) && Stats->GetCurrentHealth() > 0.f
		&& RPGPlayerSpeed::AttackScale(*Stats) > 0.f && !IsDungeonGameplayRevoked(Info->AvatarActor.Get())
		&& Info->GetAnimInstance() && DamageEffectClass && EquippedSpear(Handle, Info) && ResolveThrust()
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

void URPGSpearThrustAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	auto* Montage = ResolveThrust();
	if (!Montage || !EquippedSpear(Handle, Info) || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, AttackSpeed, NAME_None, true, 1.f, 0.f, true);
	Task->OnCompleted.AddDynamic(this, &URPGPlayerGameplayAbility::OnCompleteCallBack);
	Task->OnCancelled.AddDynamic(this, &URPGPlayerGameplayAbility::OnInterruptedCallback);
	Task->OnInterrupted.AddDynamic(this, &URPGPlayerGameplayAbility::OnInterruptedCallback);
	Task->ReadyForActivation();
	if (!IsActive() || !Info->IsNetAuthority()) return;
	auto* Anim = Info->GetAnimInstance();
	const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!Instance)
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	ActiveAnim = Anim;
	ThrustMontage = Montage;
	InstanceId = Instance->GetInstanceID();
	Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleThrust);
}

void URPGSpearThrustAbility::HandleThrust(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Spear = EquippedSpear(CurrentSpecHandle, Info);
	if (NotifyName != TEXT("SpearShieldThrustHit") || !IsActive() || bIsAbilityEnding || InstanceId == INDEX_NONE
		|| !IsValid(Pawn) || !Pawn->HasAuthority() || !Spear || !ActiveAnim.IsValid()
		|| Payload.SequenceAsset != ThrustMontage.Get() || Payload.MontageInstanceID != InstanceId
		|| Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()
		|| Info->GetAnimInstance() != ActiveAnim.Get() || !Info->AbilitySystemComponent.IsValid()
		|| Info->AbilitySystemComponent->GetAnimatingAbility() != this
		|| !CombatExecutionLifetime.IsCurrent(Pawn, Pawn) || RPGCombatControl::IsActionBlocked(Pawn)) return;

	InstanceId = INDEX_NONE;
	FRPGHitQueryContext Query;
	Query.SourceActor = Pawn;
	Query.QueryTransform = Pawn->GetActorTransform();
	Query.Profile.Shape.Type = ERPGHitQueryShape::LineSweep;
	Query.Profile.Shape.Length = 190.f;
	Query.Profile.Shape.Radius = 30.f;
	Query.Profile.Filter.bRequireLineOfSight = true;
	Query.Profile.Filter.MaxResults = 1;
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Death);
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Invincible);
	Query.IgnoredActors.Add(Spear);
	TArray<FRPGHitQueryResult> Hits;
	auto* Queries = Pawn->GetWorld()->GetSubsystem<URPGHitQuerySubsystem>();
	if (Queries && Queries->ExecuteHitQuery(Query, Hits) && !Hits.IsEmpty())
	{
		const float Damage = Spear->PlayerWeaponData.WeaponBaseDamage.GetValueAtLevel(GetAbilityLevel());
		const auto Spec = MakePlayerDamageEffectSpecHandle(DamageEffectClass, Damage);
		if (Spec.IsValid()) ApplyLegacyDamageToServerHit(Hits[0].HitResult, Spec);
	}
}

void URPGSpearThrustAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ActiveAnim.Get()) Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleThrust);
	ActiveAnim.Reset();
	ThrustMontage.Reset();
	InstanceId = INDEX_NONE;
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}
