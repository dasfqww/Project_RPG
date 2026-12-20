#include "Ability/Player/RPGSpearCombatAbility.h"

#include "Ability/Player/RPGSpearCombat.h"
#include "Ability/Player/RPGSpearThrustAbility.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"
#include "Item/Weapon/RPGSpearShieldWeapon.h"
#include "NativeGameplayTags.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGSpearCombatAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearGuard, "Player.Ability.Attack.SpearShield.Guard");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_SpearCounter, "Player.Ability.Attack.SpearShield.Counter");
	constexpr float GuardCost = 25.f;
	constexpr float StaminaPerStrike = 15.f;

	ARPGSpearShieldWeapon* EquippedSpear(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
	{
		auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
		auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
		const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
		if (!IsValid(Avatar) || !Spec || Spec->PendingRemove || Spec->RemoveAfterActivation || !Spec->Ability
			|| ASC->GetAvatarActor() != Avatar) return nullptr;
		const auto* Equipment = Avatar->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
		FRPGEquipmentSnapshot Snapshot;
		auto* Spear = Equipment && Equipment->FindWeaponSnapshot(EWeaponHandType::Count, Snapshot)
			? Cast<ARPGSpearShieldWeapon>(Snapshot.EquippedActor) : nullptr;
		if (!IsValid(Spear) || Spear->GetOwner() != Avatar) return nullptr;
		const auto* Growth = Avatar->FindComponentByClass<URPGPlayerSkillComponent>();
		if (Spec->SourceObject.Get() == Spear)
		{
			// The immutable backend loadout only takes basic thrust from the weapon.
			// A leftover direct grant cannot bypass a locked guard or an empty quick slot.
			return !Growth || Growth->IsConfigurationMutable() || Spec->Ability->GetClass() == URPGSpearThrustAbility::StaticClass()
				? Spear : nullptr;
		}

		// Guard alone can come from the class. A Pawn source by itself proves neither ownership nor unlock.
		if (Spec->SourceObject.Get() != Avatar || Spec->Ability->GetClass() != URPGSpearGuardAbility::StaticClass()) return nullptr;
		const auto* Definition = Growth ? Growth->GetPlayerClassDefinition() : nullptr;
		const auto* Owner = Avatar->FindComponentByClass<URPGPlayerClassComponent>();
		return Definition && Definition->ClassId == TEXT("SpearShieldKnight")
			&& Definition->IdentityAbility == URPGSpearGuardAbility::StaticClass() && Growth->IsClassIdentityUnlocked()
			&& Owner && Owner->CanUseAbilitySpec(Handle, URPGSpearGuardAbility::StaticClass()) ? Spear : nullptr;
	}

	bool CanPayGuard(const URPGAttributeSet* Stats)
	{
		return Stats && FMath::IsFinite(Stats->GetCurrentStamina()) && Stats->GetCurrentStamina() >= GuardCost;
	}
}

void RPGSpearCombat::RecoverStamina(UAbilitySystemComponent& ASC)
{
	const auto* Stats = ASC.GetSet<URPGAttributeSet>();
	if (!Stats) return;
	const float Missing = Stats->GetMaxStamina() - Stats->GetCurrentStamina();
	if (FMath::IsFinite(Missing) && Missing > 0.f)
		ASC.ApplyModToAttribute(URPGAttributeSet::GetCurrentStaminaAttribute(), EGameplayModOp::Additive,
			FMath::Min(Missing, StaminaPerStrike));
}

URPGSpearCombatAbility::URPGSpearCombatAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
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

UAnimMontage* URPGSpearCombatAbility::ResolveMontage() const
{
	return FindReadyMontage(GetWeaponMontagePath());
}

bool URPGSpearCombatAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	if (!Stats || !FMath::IsFinite(Stats->GetCurrentHealth()) || Stats->GetCurrentHealth() <= 0.f
		|| RPGPlayerSpeed::AttackScale(*Stats) <= 0.f || IsDungeonGameplayRevoked(Info->AvatarActor.Get())
		|| !Info->GetAnimInstance() || !DamageEffectClass || !EquippedSpear(Handle, Info)) return false;
	const auto* Montage = ResolveMontage();
	return Montage && CanStart(*Info, *Montage)
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

void URPGSpearCombatAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	auto* Montage = ResolveMontage();
	ActiveSpear = EquippedSpear(Handle, Info);
	if (!Montage || !ActiveSpear.IsValid() || !CanStart(*Info, *Montage) || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	if (!IsActive()) return;
	StrikesConsumed = 0;
	bCountered = false;
	// Counter and barrier windows use real montage seconds regardless of attack speed.
	auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, bTimedDefense ? 1.f : AttackSpeed, NAME_None, true, 1.f, 0.f, true);
	Task->OnCompleted.AddDynamic(this, &URPGPlayerGameplayAbility::OnCompleteCallBack);
	Task->OnCancelled.AddDynamic(this, &URPGPlayerGameplayAbility::OnInterruptedCallback);
	Task->OnInterrupted.AddDynamic(this, &URPGPlayerGameplayAbility::OnInterruptedCallback);
	Task->ReadyForActivation();
	if (!IsActive()) return;
	auto* Anim = Info->GetAnimInstance();
	const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!Instance || !Info->AbilitySystemComponent.IsValid() || Info->AbilitySystemComponent->GetAnimatingAbility() != this)
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	ActiveAnim = Anim;
	ActiveMontage = Montage;
	InstanceId = Instance->GetInstanceID();
	if (Strikes > 0 && Info->IsNetAuthority())
		Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleStrike);
	if (bHoldGuard)
	{
		const FName Section = Montage->GetSectionName(0);
		if (Info->IsNetAuthority()) Info->AbilitySystemComponent->CurrentMontageSetNextSectionName(Section, Section);
		else Anim->Montage_SetNextSection(Section, Section, Montage);
		auto* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, false);
		Release->OnRelease.AddDynamic(this, &ThisClass::ReleaseGuard);
		Release->ReadyForActivation();
	}
}

void URPGSpearCombatAbility::ReleaseGuard(float)
{
	if (IsActive() && !bIsAbilityEnding) OnCompleteCallBack();
}

ARPGSpearShieldWeapon* URPGSpearCombatAbility::CurrentServerWeapon(APawn* Pawn) const
{
	const auto* Info = GetCurrentActorInfo();
	const auto* Anim = ActiveAnim.Get();
	const auto* Instance = Anim && ActiveMontage.IsValid() ? Anim->GetActiveInstanceForMontage(ActiveMontage.Get()) : nullptr;
	if (!Info || !IsActive() || bIsAbilityEnding || !IsValid(Pawn) || !Pawn->HasAuthority()
		|| Info->AvatarActor.Get() != Pawn || !Instance || Instance->GetInstanceID() != InstanceId
		|| Info->GetAnimInstance() != Anim || !Info->AbilitySystemComponent.IsValid()
		|| Info->AbilitySystemComponent->GetAnimatingAbility() != this
		|| !CombatExecutionLifetime.IsCurrent(Pawn, Pawn) || RPGCombatControl::IsActionBlocked(Pawn)) return nullptr;
	auto* Spear = ActiveSpear.Get();
	return Spear && EquippedSpear(CurrentSpecHandle, Info) == Spear ? Spear : nullptr;
}

void URPGSpearCombatAbility::HandleStrike(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	auto* Spear = CurrentServerWeapon(Pawn);
	if (!Spear || NotifyName != TEXT("SpearShieldThrustHit") || StrikesConsumed >= Strikes
		|| Payload.SequenceAsset != ActiveMontage.Get() || Payload.MontageInstanceID != InstanceId
		|| Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()) return;

	++StrikesConsumed;
	const FGuid Execution = CombatExecutionId;
	TArray<FRPGHitQueryResult> Hits;
	if (!RPGSpearCombat::QueryStrike(*Pawn, *Spear, LegacyMaximumTargetsPerDamageEvent, Hits)) return;
	const float Damage = Spear->PlayerWeaponData.WeaponBaseDamage.GetValueAtLevel(GetAbilityLevel())
		* DamageScale * (bCountered ? 2.f : 1.f);
	bool bConfirmed = false;
	for (const auto& Hit : Hits)
	{
		if (Execution != CombatExecutionId || CurrentServerWeapon(Pawn) != Spear) return;
		const auto Spec = MakePlayerDamageEffectSpecHandle(DamageEffectClass, Damage);
		if (Spec.IsValid() && ApplyLegacyDamageToServerHit(Hit.HitResult, Spec)) bConfirmed = true;
	}
	// One recovery per confirmed strike, independent of how many targets it pierced.
	if (bConfirmed && Execution == CombatExecutionId && CurrentServerWeapon(Pawn) == Spear)
		RPGSpearCombat::RecoverStamina(*Info->AbilitySystemComponent.Get());
}

bool RPGSpearCombat::QueryStrike(APawn& Pawn, ARPGSpearShieldWeapon& Spear, int32 TargetLimit, TArray<FRPGHitQueryResult>& Hits)
{
	auto* World = Pawn.GetWorld();
	if (!World || !Pawn.HasAuthority() || TargetLimit < 1 || TargetLimit > 4) return false;
	FRPGHitQueryContext Query;
	Query.SourceActor = &Pawn;
	Query.QueryTransform = Pawn.GetActorTransform();
	Query.Profile.Shape.Type = ERPGHitQueryShape::LineSweep;
	Query.Profile.Shape.Length = 190.f;
	Query.Profile.Shape.Radius = 30.f;
	Query.Profile.Filter.bRequireLineOfSight = true;
	Query.Profile.Filter.MaxResults = TargetLimit;
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Death);
	Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Invincible);
	Query.IgnoredActors.Add(&Spear);
	auto* Queries = World->GetSubsystem<URPGHitQuerySubsystem>();
	return Queries && Queries->ExecuteHitQuery(Query, Hits) && !Hits.IsEmpty() && Hits.Num() <= TargetLimit;
}

bool URPGSpearCombatAbility::TryInterceptWeaponHit(APawn& Attacker, APawn& Defender)
{
	return TryInterceptImpact(Attacker, Defender, Attacker);
}

bool URPGSpearCombatAbility::TryInterceptImpact(APawn& Attacker, APawn& Defender, const AActor& Threat)
{
	if (!bTimedDefense || !CurrentServerWeapon(&Defender)) return false;
	auto* ASC = GetCurrentActorInfo()->AbilitySystemComponent.Get();
	return RPGSpearCombat::TryIntercept(Attacker, Defender, Threat, *ASC, [this, ASC]()
	{
		return BlockImpact(*ASC, ActiveAnim->Montage_GetPosition(ActiveMontage.Get()));
	});
}

bool RPGSpearCombat::TryIntercept(APawn& Attacker, APawn& Defender, const AActor& Threat, UAbilitySystemComponent& ASC,
	TFunctionRef<bool()> BlockImpact)
{
	if (!IsValid(&Attacker) || !IsValid(&Threat) || Attacker.IsActorBeingDestroyed()
		|| !Attacker.HasAuthority() || !Threat.HasAuthority() || !Defender.HasAuthority() || ASC.GetAvatarActor() != &Defender
		|| Attacker.GetWorld() != Defender.GetWorld() || Threat.GetWorld() != Defender.GetWorld()
		|| (&Threat != &Attacker && Threat.GetInstigator() != &Attacker)
		|| !URPGCombatFunctionLibrary::IsTargetPawnHostile(&Defender, &Attacker)) return false;
	const auto* Source = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Attacker);
	const auto* Stats = Source ? Source->GetSet<URPGAttributeSet>() : nullptr;
	if (!Stats || !FMath::IsFinite(Stats->GetCurrentHealth()) || Stats->GetCurrentHealth() <= 0.f
		|| Source->GetAvatarActor() != &Attacker || Source->HasMatchingGameplayTag(RPGGameplayTags::NPC_Status_Unblockable)
		|| Source->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death) || IsDungeonGameplayRevoked(&Attacker)) return false;
	// At an ally's collision point the projectile may already be behind the barrier.
	FVector Incoming = (&Threat == &Attacker) ? FVector::ZeroVector : -Threat.GetVelocity().GetSafeNormal2D();
	if (Incoming.IsNearlyZero()) Incoming = (Attacker.GetActorLocation() - Defender.GetActorLocation()).GetSafeNormal2D();
	if (Incoming.ContainsNaN() || FVector::DotProduct(Defender.GetActorForwardVector(), Incoming) < .5f) return false;
	if (!BlockImpact()) return false;

	FGameplayCueParameters Cue;
	Cue.Instigator = &Attacker;
	Cue.Location = Defender.GetActorLocation() + Incoming * 45.f + FVector(0, 0, 40.f);
	Cue.Normal = Incoming;
	ASC.ExecuteGameplayCue(FGameplayTag::RequestGameplayTag(TEXT("GameplayCue.GreatSword.ParryContact")), Cue);
	return true;
}

void URPGSpearCombatAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ActiveAnim.Get()) Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleStrike);
	ActiveAnim.Reset();
	ActiveMontage.Reset();
	ActiveSpear.Reset();
	InstanceId = INDEX_NONE;
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}

URPGSpearGuardAbility::URPGSpearGuardAbility()
{
	SetAssetTags(FGameplayTagContainer(TAG_SpearGuard));
	ActivationOwnedTags.AddTag(RPGGameplayTags::Player_Status_Blocking);
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldGuard");
	bTimedDefense = bHoldGuard = true;
	Strikes = 0;
}

bool URPGSpearGuardAbility::CanStart(const FGameplayAbilityActorInfo& Info, const UAnimMontage& Montage) const
{
	return Montage.GetNumSections() == 1 && CanPayGuard(Info.AbilitySystemComponent->GetSet<URPGAttributeSet>());
}

bool URPGSpearGuardAbility::BlockImpact(UAbilitySystemComponent& ASC, float Position)
{
	const auto* Stats = ASC.GetSet<URPGAttributeSet>();
	if (!CanPayGuard(Stats)) return false;
	ASC.ApplyModToAttribute(URPGAttributeSet::GetCurrentStaminaAttribute(), EGameplayModOp::Additive, -GuardCost);
	if (!CanPayGuard(Stats) && IsActive() && !bIsAbilityEnding) OnCompleteCallBack();
	return true;
}

URPGSpearCounterAbility::URPGSpearCounterAbility()
{
	FGameplayTagContainer Tags(TAG_SpearCounter);
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Skill")));
	SetAssetTags(Tags);
	MontagePackage = TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldCounter");
	bTimedDefense = true;
	DamageScale = 1.5f;
	CooldownSeconds = 4.f;
}

bool URPGSpearCounterAbility::BlockImpact(UAbilitySystemComponent& ASC, float Position)
{
	return RPGSpearCombat::TryCounter(bCountered, Position);
}

bool RPGSpearCombat::TryCounter(bool& bCountered, float Position)
{
	if (bCountered || !FMath::IsFinite(Position) || Position < 0.f || Position > .25f) return false;
	bCountered = true;
	return true;
}
