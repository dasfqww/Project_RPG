#include "Ability/Player/RPGElementSpellAbility.h"

#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/RPGPlayerController.h"
#include "Engine/World.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGElementSpellAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FrostWave, "Player.Ability.Skill.Elementalist.FrostWave");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FireZone, "Player.Ability.Skill.Elementalist.FireZone");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_IceSpear, "Player.Ability.Skill.Elementalist.IceSpear");
}

URPGElementSpellAbility::URPGElementSpellAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	bUseLegacyManualManaCost = false;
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

void URPGElementSpellAbility::Configure(ERPGElementSpell Kind, FGameplayTag Tag, const FString& SpellId, float DurationSeconds, float DamageFactor)
{
	FGameplayTagContainer Tags(Tag);
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack")));
	SetAssetTags(Tags);
	Spell = Kind;
	MontagePackage = TEXT("/Game/LocalRPGAnimations/Elementalist/Attack/AM_") + SpellId;
	ReleaseName = FName(*(SpellId + TEXT("Release")));
	CooldownSeconds = DurationSeconds;
	DamageScale = DamageFactor;
}

URPGFrostWaveAbility::URPGFrostWaveAbility()
{
	Configure(ERPGElementSpell::FrostWave, TAG_FrostWave, TEXT("FrostWave"), 4.f, .6f);
}

URPGFireZoneAbility::URPGFireZoneAbility()
{
	Configure(ERPGElementSpell::FireZone, TAG_FireZone, TEXT("FireZone"), 6.f, .4f);
}

URPGIceSpearAbility::URPGIceSpearAbility()
{
	Configure(ERPGElementSpell::IceSpear, TAG_IceSpear, TEXT("IceSpear"), 3.f, 2.f);
}

const URPGElementSpellAbility* URPGElementSpellAbility::ForSkill(FGameplayTag Tag)
{
	if (Tag == TAG_FrostWave) return GetDefault<URPGFrostWaveAbility>();
	if (Tag == TAG_FireZone) return GetDefault<URPGFireZoneAbility>();
	if (Tag == TAG_IceSpear) return GetDefault<URPGIceSpearAbility>();
	return nullptr;
}

UAnimMontage* URPGElementSpellAbility::ResolveLocalMontage() const
{
	auto* Montage = FindReadyMontage(GetWeaponMontagePath());
	if (!Montage || Montage->HasRootMotion() || Montage->SlotAnimTracks.Num() != 1
		|| Montage->SlotAnimTracks[0].SlotName != TEXT("UpperBodySlot")) return nullptr;
	int32 Releases = 0;
	for (const auto& Event : Montage->Notifies)
	{
		const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
		if (!Notify || FName(Notify->GetNotifyName_Implementation()) != ReleaseName) continue;
		const float Time = Event.GetTriggerTime();
		if (!(Time > 0.f && Time < Montage->GetPlayLength())) return nullptr;
		++Releases;
	}
	return Releases == 1 ? Montage : nullptr;
}

bool URPGElementSpellAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	return Stats && FMath::IsFinite(Stats->GetCurrentHealth()) && Stats->GetCurrentHealth() > 0.f
		&& Info->GetAnimInstance() && RPGPlayerSpeed::AttackScale(*Stats) > 0.f
		&& !IsDungeonGameplayRevoked(Info->AvatarActor.Get()) && DamageEffectClass
		&& FRPGElementCast::FindStaff(Info->AvatarActor.Get(), Handle) && ResolveLocalMontage()
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags);
}

void URPGElementSpellAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	Super::ActivateAbility(Handle, Info, Activation, Event);
	if (!IsActive()) return;
	auto* Pawn = Cast<APawn>(Info->AvatarActor.Get());
	auto* Staff = FRPGElementCast::FindStaff(Pawn, Handle);
	auto* Montage = ResolveLocalMontage();
	if (!Pawn || !Staff || !Montage || AttackSpeed <= 0.f || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	if (!IsActive()) return;
	if (Info->IsNetAuthority()) Origin = FRPGElementCast(*Pawn, *Staff, Handle);
	bReleased = false;
	auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, AttackSpeed, NAME_None, true, 1.f, 0.f, true);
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
	if (Info->IsNetAuthority())
	{
		ActiveAnim = Anim;
		ActiveMontage = Montage;
		InstanceId = Instance->GetInstanceID();
		Anim->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &ThisClass::HandleRelease);
	}
	if (Spell == ERPGElementSpell::FireZone) BindGroundTarget(*Info);
}

void URPGElementSpellAbility::BindGroundTarget(const FGameplayAbilityActorInfo& Info)
{
	// Lock-on is local. Send only the candidate pawn, never a position or a claimed hit.
	auto* ASC = Info.AbilitySystemComponent.Get();
	const auto Key = CurrentActivationInfo.GetActivationPredictionKey();
	if (Info.IsLocallyControlled())
	{
		const auto* Controller = Cast<ARPGPlayerController>(Info.PlayerController.Get());
		LockHint = Controller ? Cast<APawn>(Controller->GetSkillLockedTarget()) : nullptr;
		if (IsPredictingClient() && LockHint.IsValid())
		{
			auto* Actors = new FGameplayAbilityTargetData_ActorArray();
			Actors->TargetActorArray.Add(LockHint.Get());
			FScopedPredictionWindow Prediction(ASC, true);
			ASC->CallServerSetReplicatedTargetData(CurrentSpecHandle, Key,
				FGameplayAbilityTargetDataHandle(Actors), {}, ASC->ScopedPredictionKey);
		}
	}
	else if (Info.IsNetAuthority())
	{
		LockDelegate = ASC->AbilityTargetDataSetDelegate(CurrentSpecHandle, Key)
			.AddUObject(this, &ThisClass::ReceiveGroundTarget);
		ASC->CallReplicatedTargetDataDelegatesIfSet(CurrentSpecHandle, Key);
	}
}

void URPGElementSpellAbility::ReceiveGroundTarget(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag)
{
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	const auto* Entry = Data.Num() == 1 ? Data.Get(0) : nullptr;
	if (Entry && Entry->GetScriptStruct() == FGameplayAbilityTargetData_ActorArray::StaticStruct()
		&& !bReleased && !LockHint.IsValid())
	{
		const auto& Targets = static_cast<const FGameplayAbilityTargetData_ActorArray*>(Entry)->TargetActorArray;
		if (Targets.Num() == 1) LockHint = Cast<APawn>(Targets[0].Get());
	}
	if (ASC) ASC->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
}

bool URPGElementSpellAbility::ResolveGround(APawn& Source, const FRPGElementCast& CastAtRelease,
	APawn* Candidate, FVector& Location)
{
	const FVector Start = Source.GetActorLocation();
	const FRotator Aim = Source.GetControlRotation().GetNormalized();
	if (Aim.ContainsNaN() || Start.ContainsNaN()) return false;
	const FVector Facing = FRotator(0, Aim.Yaw, 0).Vector();
	constexpr double Range = 1200.;
	// A horizontal cast lands six metres ahead. Pitch farther down to pull the zone closer.
	const double Distance = FMath::Clamp(600. + Aim.Pitch * 10., 100., Range);
	FVector Desired = Start + Facing * Distance;
	if (auto* Target = IsValid(Candidate) ? Candidate : nullptr)
	{
		const FVector Offset = Target->GetActorLocation() - Start;
		if (Target->GetWorld() == Source.GetWorld() && Offset.SizeSquared() <= Range * Range
			&& FVector::DotProduct(Facing, Offset.GetSafeNormal2D()) >= .7
			&& URPGCombatFunctionLibrary::IsTargetPawnHostile(&Source, Target)
			&& FRPGApprovedHitContext(&Source, Target).IsCurrent(&Source, Target))
			Desired = Target->GetActorLocation();
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ElementFireZone), false, &Source);
	Params.AddIgnoredActor(CastAtRelease.Weapon.Get());
	FCollisionObjectQueryParams Ground(ECC_WorldStatic);
	FHitResult Floor;
	auto* World = Source.GetWorld();
	if (!World->LineTraceSingleByObjectType(Floor, Desired + FVector(0, 0, 125), Desired - FVector(0, 0, 350), Ground, Params)
		|| Floor.bStartPenetrating || Floor.ImpactNormal.Z < .7f || FMath::Abs(Start.Z - Floor.ImpactPoint.Z) > 350.) return false;
	Location = Floor.ImpactPoint + FVector(0, 0, 4);
	// An enemy standing on the intended ground must not count as cover.
	FCollisionResponseParams Cover;
	Cover.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	return !World->LineTraceTestByChannel(Start, Location + FVector(0, 0, 25), ECC_Visibility, Params, Cover);
}

void URPGElementSpellAbility::HandleRelease(FName CueName, const FBranchingPointNotifyPayload& Payload)
{
	const auto* Info = GetCurrentActorInfo();
	auto* Pawn = Info ? Cast<APawn>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Anim = ActiveAnim.Get();
	const auto* Instance = Anim && ActiveMontage.IsValid() ? Anim->GetActiveInstanceForMontage(ActiveMontage.Get()) : nullptr;
	if (CueName != ReleaseName || bReleased || !IsActive() || bIsAbilityEnding || !ASC || ASC->GetAnimatingAbility() != this
		|| !Instance || Instance->GetInstanceID() != InstanceId || Payload.MontageInstanceID != InstanceId
		|| Payload.SequenceAsset != ActiveMontage.Get() || Payload.SkelMeshComponent != Info->SkeletalMeshComponent.Get()
		|| !IsValid(Payload.SkelMeshComponent) || Payload.SkelMeshComponent->GetAnimInstance() != Anim
		|| !Origin.IsCurrent(Pawn) || !CombatExecutionLifetime.IsCurrent(Pawn, Pawn) || RPGCombatControl::IsActionBlocked(Pawn)) return;
	bReleased = true;
	const float Base = Origin.Weapon->PlayerWeaponData.WeaponBaseDamage.GetValueAtLevel(GetAbilityLevel());
	const auto Damage = MakePlayerDamageEffectSpecHandle(DamageEffectClass, Base * DamageScale);
	const FRPGElementCast CastAtRelease = Origin;
	ReleaseSpell(*Pawn, CastAtRelease, LockHint.Get(), Damage);
}

void URPGElementSpellAbility::ReleaseSpell(APawn& Source, const FRPGElementCast& CastAtRelease,
	APawn* Candidate, const FGameplayEffectSpecHandle& Damage) const
{
	if (!Source.HasAuthority() || !Damage.IsValid() || !CastAtRelease.IsCurrent(&Source)) return;
	FVector Location = Source.GetActorLocation();
	const FVector Facing = Source.GetActorForwardVector().GetSafeNormal2D();
	if (Facing.ContainsNaN() || Facing.IsNearlyZero()) return;
	if (Spell == ERPGElementSpell::FireZone && !ResolveGround(Source, CastAtRelease, Candidate, Location)) return;
	ARPGElementSpell::Release(Source, CastAtRelease, Spell, FTransform(Facing.Rotation(), Location), Damage);
}

void URPGElementSpellAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
	if (!IsEndAbilityValid(Handle, Info)) return;
	if (auto* Anim = ActiveAnim.Get()) Anim->OnPlayMontageNotifyBegin.RemoveDynamic(this, &ThisClass::HandleRelease);
	if (LockDelegate.IsValid() && Info->AbilitySystemComponent.IsValid())
	{
		auto* ASC = Info->AbilitySystemComponent.Get();
		const auto Key = Activation.GetActivationPredictionKey();
		ASC->AbilityTargetDataSetDelegate(Handle, Key).Remove(LockDelegate);
		ASC->ConsumeClientReplicatedTargetData(Handle, Key);
	}
	LockDelegate.Reset();
	LockHint.Reset();
	ActiveAnim.Reset();
	ActiveMontage.Reset();
	InstanceId = INDEX_NONE;
	bReleased = true;
	Origin = {};
	Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}
