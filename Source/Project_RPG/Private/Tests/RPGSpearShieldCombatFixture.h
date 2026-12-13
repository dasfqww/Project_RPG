#pragma once

#include "AIController.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/Combat/NPCCombatComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Engine/World.h"
#include "RPGGameplayTags.h"
#include "Tests/RPGSkillDamageSecurityTestFixture.h"

namespace RPGSpearShieldTest
{
	inline ARPGSkillDamageSecurityTestPawn* SpawnEnemy(ARPGPlayer& Player, double Offset = 115.)
	{
		auto* World = Player.GetWorld();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Target = World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(
			Player.GetActorLocation() + Player.GetActorForwardVector() * Offset, FRotator::ZeroRotator, Params);
		auto* Enemy = World->SpawnActor<AAIController>();
		if (!Target || !Enemy) return nullptr;
		Enemy->SetGenericTeamId(FGenericTeamId(1));
		Enemy->Possess(Target);
		auto* Combat = NewObject<UNPCCombatComponent>(Target);
		Target->AddInstanceComponent(Combat);
		Combat->RegisterComponent();
		return Target;
	}

	// Enter through the same NPC overlap handler as a weapon contact. A blocked
	// contact must suppress the hit event, including the reaction it would start.
	inline int32 DispatchContact(ARPGSkillDamageSecurityTestPawn& Enemy, APawn& Defender)
	{
		auto* Combat = Enemy.FindComponentByClass<UNPCCombatComponent>();
		if (!Combat) return INDEX_NONE;
		int32 Count = 0;
		const FGameplayTag Tag = RPGGameplayTags::Shared_Event_Hit;
		auto& Events = Enemy.ASC()->GenericGameplayEventCallbacks;
		const auto Observer = Events.FindOrAdd(Tag).AddLambda([&](const FGameplayEventData* Event)
		{
			if (Event && Event->Target == &Defender) ++Count;
		});
		Combat->ToggleCurrentEquippedWeaponCollision(false);
		Combat->OnHitTargetActor(&Defender);
		Combat->OnHitTargetActor(&Defender); // Same window cannot dispatch/spend twice.
		Events.FindOrAdd(Tag).Remove(Observer);
		return Count;
	}

	inline void SetStamina(URPGAbilitySystemComponent& ASC, float Stamina)
	{
		ASC.SetNumericAttributeBase(URPGAttributeSet::GetMaxStaminaAttribute(), 100.f);
		ASC.SetNumericAttributeBase(URPGAttributeSet::GetCurrentStaminaAttribute(), Stamina);
	}
}
