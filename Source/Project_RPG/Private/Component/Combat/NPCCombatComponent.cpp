// Fill out your copyright notice in the Description page of Project Settings.


#include "Component/Combat/NPCCombatComponent.h"
#include "Component/Combat/RPGJustGuardComponent.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Ability/RPGGameplayAbility.h"
#include "Ability/Player/RPGSpearTechniques.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "RPGGameplayTags.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Components/BoxComponent.h"

#include "RPGDebugHelper.h"

void UNPCCombatComponent::OnHitTargetActor(AActor* HitActor)
{
	auto* Attacker = GetOwningPawn();
	auto* Defender = Cast<APawn>(HitActor);
	if (!IsValid(Attacker) || !Attacker->HasAuthority() || !IsValid(Defender) ||
		!Defender->HasAuthority() || IsDungeonGameplayRevoked(Attacker) ||
		!URPGCombatFunctionLibrary::IsTargetPawnHostile(Attacker, Defender) ||
		OverlappedActors.Contains(Defender))
		return;

	// Record each victim independently for this collision window, including a guard.
	OverlappedActors.AddUnique(Defender);
	const bool bUnblockable = URPGAbilityFunctionLibrary::NativeDoesActorHaveTag(
		Attacker, RPGGameplayTags::NPC_Status_Unblockable);
	if (!bUnblockable)
	{
		auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Defender);
		auto* Counter = ASC && ASC->GetAvatarActor() == Defender ?
			Cast<URPGGameplayAbility>(ASC->GetAnimatingAbility()) : nullptr;
		// A committed class counter retains its original intercept and strike behavior.
		if (Counter && Counter->TryInterceptWeaponHit(*Attacker, *Defender)) return;
		if (auto* Guard = Defender->FindComponentByClass<URPGJustGuardComponent>())
			if (Guard->TryConsumeGuard(*Attacker, *Attacker)) return;
		if (URPGSpearBarrierAbility::TryProtectAlly(*Attacker, *Defender)) return;
	}

	// A just guard never dispatches this event, so the existing damage and reaction
	// paths cannot apply health damage, stagger, knockback or other on-hit effects.
	FGameplayEventData EventData;
	EventData.Instigator = Attacker;
	EventData.Target = Defender;
	UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(
		Attacker, RPGGameplayTags::Shared_Event_Hit, EventData);
}

void UNPCCombatComponent::ToggleBodyCollsionBoxCollision(bool bShouldEnable, EToggleDamageType ToggleDamageType)
{
	ARPGNonPlayerCharacter* OwningNPC = GetOwningPawn<ARPGNonPlayerCharacter>();

	check(OwningNPC);

	UBoxComponent* LeftHandCollisionBox = OwningNPC->GetLeftHandCollisionBox();
	UBoxComponent* RightHandCollisionBox = OwningNPC->GetRightHandCollisionBox();

	check(LeftHandCollisionBox && RightHandCollisionBox);

	switch (ToggleDamageType)
	{
	case EToggleDamageType::LeftHand:
		LeftHandCollisionBox->SetCollisionEnabled(bShouldEnable ? ECollisionEnabled::QueryOnly 
			: ECollisionEnabled::NoCollision);
		break;

	case EToggleDamageType::RightHand:
		RightHandCollisionBox->SetCollisionEnabled(bShouldEnable ? ECollisionEnabled::QueryOnly 
			: ECollisionEnabled::NoCollision);
		break;

	default:
		break;
	}

	if (!bShouldEnable)
	{
		OverlappedActors.Empty();
	}
}
