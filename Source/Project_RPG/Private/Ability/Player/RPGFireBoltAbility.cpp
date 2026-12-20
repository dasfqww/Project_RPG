#include "Ability/Player/RPGFireBoltAbility.h"
#include "Ability/Skill/RPGElementClassSkillAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "GameplayEffect.h"
#include "Item/RPGFireBoltProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGFireBoltAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FireBolt, "Player.Ability.Attack.Light.FireBolt");
	const FName FireBoltNotify(TEXT("FireBoltRelease"));
}

URPGFireBoltAbility::URPGFireBoltAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_FireBolt);
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill")));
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

UAnimMontage* URPGFireBoltAbility::ResolveLocalMontage()
{
	auto* Montage = FindReadyMontage(GetDefault<URPGFireBoltAbility>()->GetWeaponMontagePath());
	return Montage && !Montage->HasRootMotion() && Montage->SlotAnimTracks.Num() == 1
		&& Montage->SlotAnimTracks[0].SlotName == TEXT("UpperBodySlot") ? Montage : nullptr;
}

ARPGPlayerWeapon* URPGFireBoltAbility::ResolveWeapon(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
{
	return FRPGElementCast::FindStaff(Info ? Info->AvatarActor.Get() : nullptr, Handle);
}

bool URPGFireBoltAbility::AdvanceFusion(APawn& Source, ARPGPlayerWeapon& Weapon, bool bFire)
{
	if (!Source.HasAuthority() || !IsValid(Source.GetController())) return false;
	auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Source);
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromClass(StaticClass()) : nullptr;
	auto* Chain = Spec && !Spec->PendingRemove && Spec->SourceObject.Get() == &Weapon
		? Cast<URPGFireBoltAbility>(Spec->GetPrimaryInstance()) : nullptr;
	if (!Chain) return false;
	if (!URPGElementFusionAbility::AllowsFusion(Source, *ASC))
	{
		Chain->ChainDeadline = 0.;
		Chain->bFusionReady = false;
		return false;
	}

	const double Now = Source.GetWorld()->GetTimeSeconds();
	const bool bContinues = Now < Chain->ChainDeadline && Chain->ChainController.Get() == Source.GetController()
		&& Chain->ChainLifetime.IsCurrent(&Source, &Source);
	const bool bExplode = bContinues && Chain->bFusionReady;
	Chain->bFusionReady = !bExplode && bContinues && Chain->bLastWasFire != bFire;
	Chain->bLastWasFire = bFire;
	Chain->ChainDeadline = bExplode ? 0. : Now + 8.;
	Chain->ChainController = Source.GetController();
	Chain->ChainLifetime = FRPGApprovedHitContext(&Source, &Source);
	return bExplode;
}

bool URPGFireBoltAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	return Info && Info->GetAnimInstance() && Stats && FMath::IsFinite(Stats->GetCurrentHealth())
		&& Stats->GetCurrentHealth() > 0.f && RPGPlayerSpeed::AttackScale(*Stats) > 0.f
		&& DamageEffectClass && ResolveWeapon(Handle, Info) && ResolveLocalMontage()
		&& !IsDungeonGameplayRevoked(Info->AvatarActor.Get())
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

void URPGFireBoltAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	ActiveMontage = ResolveLocalMontage();
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	const float Rate = Stats ? RPGPlayerSpeed::AttackScale(*Stats) : 0.f;
	if (!ActiveMontage || !ResolveWeapon(Handle, Info) || Rate <= 0.f || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	bReleaseConsumed = false;
	bFired = false;
	auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, ActiveMontage, Rate, NAME_None, true, 1.f, 0.f, true);
	Task->OnCompleted.AddDynamic(this, &ThisClass::HandleCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::HandleInterrupted);
	Task->OnCancelled.AddDynamic(this, &ThisClass::HandleInterrupted);
	Task->ReadyForActivation();
	if (!IsActive() || !Info->IsNetAuthority()) return;
	auto* Anim = Info->GetAnimInstance();
	const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr;
	if (!Instance)
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	ReleaseAnim = Anim;
	MontageInstanceId = Instance->GetInstanceID();
	Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleRelease);
}

void URPGFireBoltAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Weapon = ResolveWeapon(CurrentSpecHandle, Info);
	if (NotifyName != FireBoltNotify || bReleaseConsumed || !IsActive() || bIsAbilityEnding
		|| !IsValid(Pawn) || !Pawn->HasAuthority() || !IsValid(Pawn->GetController()) || !ASC || ASC->GetAnimatingAbility() != this
		|| !Weapon || !ReleaseAnim.IsValid() || Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()
		|| !IsValid(Payload.SkelMeshComponent) || Payload.SkelMeshComponent->GetAnimInstance() != ReleaseAnim.Get()
		|| Payload.SequenceAsset != ActiveMontage || Payload.MontageInstanceID != MontageInstanceId
		|| !CombatExecutionLifetime.IsCurrent(Pawn, Pawn) || RPGCombatControl::IsActionBlocked(Pawn))
		return;

	bReleaseConsumed = true;
	const float Damage = Weapon->PlayerWeaponData.WeaponBaseDamage.GetValueAtLevel(GetAbilityLevel());
	if (!FMath::IsFinite(Damage) || Damage <= 0.f || !DamageEffectClass) return;
	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(Weapon);
	Context.AddInstigator(Pawn, Pawn);
	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(DamageEffectClass, GetAbilityLevel(), Context);
	if (!Spec.IsValid()) return;
	Spec.Data->SetSetByCallerMagnitude(RPGGameplayTags::Shared_SetByCaller_BaseDamage, Damage);

	// Start the authoritative sweep at the caster to prevent a hand pose from skipping cover.
	const FVector Direction = Pawn->GetActorForwardVector().GetSafeNormal2D();
	if (Direction.ContainsNaN() || Direction.IsNearlyZero()) return;
	const FTransform Transform(Direction.Rotation(), Pawn->GetActorLocation() + FVector(0, 0, 15));
	auto* Bolt = Pawn->GetWorld()->SpawnActorDeferred<ARPGFireBoltProjectile>(
		ARPGFireBoltProjectile::StaticClass(), Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Bolt)) return;
	const FGuid Execution = GetCombatExecutionId();
	Bolt->InitializeShot(*Pawn, *Weapon, CurrentSpecHandle, Spec);
	Bolt->FinishSpawning(Transform);
	if (IsActive() && Execution == GetCombatExecutionId()) bFired = true;
}

void URPGFireBoltAbility::HandleCompleted()
{
	// A predicted client has no projectile of its own. Only the authoritative cast must have fired.
	const bool bMissedRelease = CurrentActorInfo && CurrentActorInfo->IsNetAuthority() && !bFired;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bMissedRelease);
}

void URPGFireBoltAbility::HandleInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void URPGFireBoltAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ReleaseAnim.Get())
		Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	ReleaseAnim.Reset();
	ActiveMontage = nullptr;
	MontageInstanceId = INDEX_NONE;
	bReleaseConsumed = true;
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}
