#include "Ability/Skill/RPGGreatSwordCounterAbility.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/HitQuery/RPGHitQueryTypes.h"
#include "Component/Combat/PawnCombatComponent.h"
#include "Component/Combat/RPGCombatReactionComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/RPGWeaponBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NativeGameplayTags.h"
#include "RPGGameplayTags.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGGreatSwordCounterAbility)

namespace
{
	constexpr float SecondInputWaitSeconds = 1.35f;
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ParryContactCue, "GameplayCue.GreatSword.ParryContact");

	const UBoxComponent* GetWeaponBox(const APawn& Pawn)
	{
		const auto* Combat = Pawn.FindComponentByClass<UPawnCombatComponent>();
		const auto* Weapon = Combat ? Combat->GetCharacterCurrentEquippedWeapon() : nullptr;
		return IsValid(Weapon) ? Weapon->GetWeaponCollisionBox() : nullptr;
	}

	FVector GetParryContact(const APawn& Defender, const APawn& Attacker)
	{
		const auto* Blade = GetWeaponBox(Defender);
		if (!Blade) return Defender.GetPawnViewLocation() + Defender.GetActorForwardVector() * 40.f;
		const FVector Center = Blade->GetComponentLocation();
		const auto* Incoming = GetWeaponBox(Attacker);
		if (!Incoming) return Center;
		const FVector HalfBlade = Blade->GetUpVector() * Blade->GetScaledBoxExtent().Z;
		return FMath::ClosestPointOnSegment(Incoming->GetComponentLocation(), Center - HalfBlade, Center + HalfBlade);
	}

	bool IsDoubleParryPrototypeEnabled(const UWorld* World)
	{
#if !UE_BUILD_SHIPPING
		return World && World->GetNetMode() == NM_Standalone
			&& FParse::Param(FCommandLine::Get(), TEXT("RPGDoubleParryPrototype"));
#else
		return false;
#endif
	}
}

bool URPGGreatSwordCounterAbility::TryInterceptWeaponHit(APawn& Attacker, APawn& Defender)
{
	const auto* Info = GetCurrentActorInfo();
	auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	const auto* Anim = Info ? Info->GetAnimInstance() : nullptr;
	auto* Montage = ActiveSkillSpec.Montage.Get();
	if (!Defender.HasAuthority() || GetSkillSourceActor() != &Defender || !IsActive() || bIsAbilityEnding
		|| !bSkillCommitted || !ASC || ASC->GetAnimatingAbility() != this
		|| !Anim || !Montage || !Anim->Montage_IsPlaying(Montage)
		|| !CastEquipmentEffectLifetime.IsCurrent(&Defender, &Defender))
	{
		return false;
	}

	const bool bSecondGuard = GuardStage == EGuardStage::SecondGuard;
	if (GuardStage != EGuardStage::FirstGuard && (!bSecondGuard || CounterTarget.Get() != &Attacker))
	{
		return false;
	}

	const float Position = Anim->Montage_GetPosition(Montage);
	const FVector ToAttacker = Attacker.GetActorLocation() - Defender.GetActorLocation();
	if (Position < 0.07f || Position > 0.33f
		|| ToAttacker.SizeSquared() > FMath::Square(270.f)
		|| FVector::DotProduct(Defender.GetActorForwardVector(), ToAttacker.GetSafeNormal2D()) < 0.5f
		|| !URPGCombatFunctionLibrary::IsTargetPawnHostile(&Defender, &Attacker))
	{
		return false;
	}

	GuardStage = bSecondGuard ? EGuardStage::SecondParry : EGuardStage::FirstParry;
	CounterTarget = &Attacker;
	FGameplayCueParameters Cue;
	Cue.Instigator = &Attacker;
	Cue.Location = GetParryContact(Defender, Attacker);
	Cue.Normal = ToAttacker.GetSafeNormal2D();
	ASC->ExecuteGameplayCue(ParryContactCue, Cue);
	return true;
}

void URPGGreatSwordCounterAbility::InputPressed(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputPressed(Handle, ActorInfo, ActivationInfo);
	const bool bNewPress = bGuardInputReleased;
	bGuardInputReleased = false;
	if (!bNewPress || GuardStage != EGuardStage::WaitingForSecondInput || !IsActive() || bIsAbilityEnding
		|| !IsDoubleParryPrototypeEnabled(GetWorld()))
	{
		return;
	}

	auto* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	auto* Anim = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
	auto* Montage = ActiveSkillSpec.Montage.Get();
	if (!ASC || ASC->GetAnimatingAbility() != this || !Anim || !Montage || !Anim->Montage_IsPlaying(Montage))
	{
		FinishSkillExecution(true);
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(SecondInputTimeout);
	GuardStage = EGuardStage::SecondGuard;
	Anim->Montage_SetPosition(Montage, 0.f);
	Anim->Montage_SetPlayRate(Montage, GuardPlayRate);
}

void URPGGreatSwordCounterAbility::InputReleased(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);
	bGuardInputReleased = IsActive() && !bIsAbilityEnding;
}

void URPGGreatSwordCounterAbility::OnSecondInputTimedOut()
{
	if (GuardStage == EGuardStage::WaitingForSecondInput)
	{
		FinishSkillExecution(false);
	}
}

void URPGGreatSwordCounterAbility::HandleApplyAOEDamage(const FGameplayEventData& Payload)
{
	auto* Defender = Cast<APawn>(GetSkillSourceActor());
	const auto* Info = GetCurrentActorInfo();
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	auto* Anim = Info ? Info->GetAnimInstance() : nullptr;
	auto* Montage = ActiveSkillSpec.Montage.Get();
	if (!IsValid(Defender) || !IsActive() || bIsAbilityEnding || !bSkillCommitted || Payload.Instigator != Defender
		|| !ASC || ASC->GetAnimatingAbility() != this || !Anim || !Montage || !Anim->Montage_IsPlaying(Montage))
	{
		return;
	}
	// The first authored marker ends the guard before the strike animation.
	// Only the server determines whether the guard succeeded.
	if (!Defender->HasAuthority()) return;
	UWorld* World = GetWorld();
	const bool bDoubleParry = IsDoubleParryPrototypeEnabled(World);
	if (Anim->Montage_GetPosition(Montage) < 0.7f)
	{
		if (GuardStage == EGuardStage::FirstGuard || GuardStage == EGuardStage::SecondGuard)
		{
			FinishSkillExecution(false);
		}
		else if (bDoubleParry && GuardStage == EGuardStage::FirstParry)
		{
			GuardStage = EGuardStage::WaitingForSecondInput;
			GuardPlayRate = Anim->Montage_GetPlayRate(Montage);
			// Hold only this montage at the end of the guard, never the world.
			Anim->Montage_SetPlayRate(Montage, 0.f);
			World->GetTimerManager().SetTimer(SecondInputTimeout, this,
				&ThisClass::OnSecondInputTimedOut, SecondInputWaitSeconds, false);
		}
		return;
	}

	const EGuardStage RequiredParry = bDoubleParry ? EGuardStage::SecondParry : EGuardStage::FirstParry;
	if (GuardStage != RequiredParry) return;

	auto* Target = CounterTarget.Get();
	CounterTarget.Reset();
	GuardStage = EGuardStage::Spent;
	if (!IsValid(Target) || !CastEquipmentEffectLifetime.IsCurrent(Defender, Defender)) return;
	const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (TargetASC && TargetASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return;

	TArray<FRPGHitQueryResult> Hits;
	if (!ExecuteActiveSkillHitQuery(Hits)) return;
	const auto* Match = Hits.FindByPredicate([Target](const FRPGHitQueryResult& Hit)
	{
		return Hit.TargetActor == Target;
	});
	if (!Match || !DamageEffectClass) return;

	const uint64 Serial = SkillDamageActivationSerial;
	FText Error;
	const float Damage = ActiveSkillSpec.ScaleHitDamage(ActiveSkillSpec.BaseDamage, CommittedClassDamageMultiplier);
	if (!ApplySkillDamageToServerHit(Defender, Match->HitResult, DamageEffectClass, Damage,
		FGameplayTag(), ActiveSkillSpec.SecurityProfile, Error)) return;
	URPGCombatReactionComponent::PresentApprovedImpact(Defender, Match->HitResult, HitEffect);
	if (IsActive() && Serial == SkillDamageActivationSerial)
	{
		if (const auto* Policy = Cast<IRPGClassSkillPolicy>(ActiveClassSkillPolicy))
			Policy->OnClassSkillHitConfirmed(*this);
	}
}

void URPGGreatSwordCounterAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo)) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SecondInputTimeout);
	}
	CounterTarget.Reset();
	GuardStage = EGuardStage::FirstGuard;
	GuardPlayRate = 1.f;
	bGuardInputReleased = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
