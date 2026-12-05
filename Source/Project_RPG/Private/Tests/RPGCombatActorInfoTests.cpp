#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Combat/RPGCombatControlTypes.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGCombatActorInfoReadinessTest,"ProjectRPG.Combat.Control.ActorInfoReadiness",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGCombatActorInfoReadinessTest::RunTest(const FString&)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass()));
	if (!World) return false;
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay(); World->GetWorldSettings()->NotifyBeginPlay();
	auto* Character=World->SpawnActor<ARPGStunTestCharacter>();
	if (!Character) return false;
	auto* ASC=Character->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Character,Character);
	// Animation can query the replicated pawn during construction, before
	// possession or PlayerState setup has initialized GAS actor info.
	auto Previous=ASC->AbilityActorInfo;
	ASC->AbilityActorInfo.Reset();
	TestFalse(TEXT("Uninitialized ASC cannot report action blocking"),RPGCombatControl::IsActionBlocked(Character));
	TestFalse(TEXT("Uninitialized ASC cannot report stun"),RPGCombatControl::IsStunned(Character));
	ASC->AbilityActorInfo=MoveTemp(Previous);
	ASC->AddLooseGameplayTag(RPGCombatControl::StunTag());
	TestTrue(TEXT("Initialized ASC still reports action blocking"),RPGCombatControl::IsActionBlocked(Character));
	TestTrue(TEXT("Initialized ASC still reports stun"),RPGCombatControl::IsStunned(Character));
	ASC->RemoveLooseGameplayTag(RPGCombatControl::StunTag());
	return true;
}
#endif
