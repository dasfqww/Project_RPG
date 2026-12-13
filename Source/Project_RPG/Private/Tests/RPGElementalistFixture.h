#pragma once

#include "Components/CapsuleComponent.h"
#include "Tests/RPGSpearShieldCombatFixture.h"

namespace RPGElementalistTest
{
	// Keep both server arenas on the same team and collision setup, with room to
	// observe the replicated flight well before the first blocking contact.
	inline ARPGSkillDamageSecurityTestPawn* SpawnTarget(ARPGPlayer& Player, double Distance = 1150.)
	{
		auto* Target = RPGSpearShieldTest::SpawnEnemy(Player, Distance);
		if (Target)
		{
			auto* Capsule = CastChecked<UCapsuleComponent>(Target->GetRootComponent());
			Capsule->SetCapsuleSize(55.f, 90.f);
			Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		}
		return Target;
	}
}
