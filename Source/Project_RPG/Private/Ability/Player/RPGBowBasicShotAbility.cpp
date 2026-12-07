#include "Ability/Player/RPGBowBasicShotAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"
#include "Item/RPGBowArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/PackageName.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGBowBasicShotAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BowShot, "Player.Ability.Attack.Light.Bow");
	const FName ReleaseName(TEXT("BowShotRelease"));
	const TCHAR* MontagePackage = TEXT("/Game/LocalRPGAnimations/Bow/Attack/AM_BowBasicShot");
}

URPGBowBasicShotAbility::URPGBowBasicShotAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	FGameplayTagContainer Tags;
	Tags.AddTag(TAG_BowShot);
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

UAnimMontage* URPGBowBasicShotAbility::ResolveLocalMontage()
{
	// The licensed pack and derivatives are local-only; never play a sword fallback.
	return FPackageName::DoesPackageExist(MontagePackage)
		? LoadObject<UAnimMontage>(nullptr, TEXT("/Game/LocalRPGAnimations/Bow/Attack/AM_BowBasicShot.AM_BowBasicShot"))
		: nullptr;
}

ARPGPlayerWeapon* URPGBowBasicShotAbility::ResolveWeapon(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
	auto* Weapon = Spec && !Spec->PendingRemove ? Cast<ARPGPlayerWeapon>(Spec->SourceObject.Get()) : nullptr;
	const auto* Equipment = Avatar ? Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>() : nullptr;
	FRPGEquipmentSnapshot Snapshot;
	return IsValid(Weapon) && Weapon->GetOwner() == Avatar && Weapon->GetWeaponType() == ERPGGladiatorWeaponType::Bow
		&& Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
		&& Snapshot.EquippedActor == Weapon ? Weapon : nullptr;
}

bool URPGBowBasicShotAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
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

void URPGBowBasicShotAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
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

void URPGBowBasicShotAbility::HandleRelease(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Weapon = ResolveWeapon(CurrentSpecHandle, Info);
	if (NotifyName != ReleaseName || bReleaseConsumed || !IsActive() || bIsAbilityEnding
		|| !IsValid(Pawn) || !Pawn->HasAuthority() || !ASC || ASC->GetAnimatingAbility() != this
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

	// This is a stylized, straight game-space projectile. Use the server's
	// character facing, never a client-supplied impact or collision target.
	const FVector Direction = Pawn->GetActorForwardVector().GetSafeNormal2D();
	if (Direction.ContainsNaN() || Direction.IsNearlyZero()) return;
	const FTransform Transform(Direction.Rotation(), Pawn->GetActorLocation());
	auto* Arrow = Pawn->GetWorld()->SpawnActorDeferred<ARPGBowArrowProjectile>(
		ARPGBowArrowProjectile::StaticClass(), Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Arrow)) return;
	Arrow->InitializeShot(*Pawn, *Weapon, CurrentSpecHandle, Spec);
	Arrow->FinishSpawning(Transform);
}

void URPGBowBasicShotAbility::HandleCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void URPGBowBasicShotAbility::HandleInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void URPGBowBasicShotAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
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
