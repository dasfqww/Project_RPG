#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RPGGameplayTags.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGAirborneDeathTest, "ProjectRPG.Combat.NPCDeath.AirborneMomentum",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGAirborneDeathTest::RunTest(const FString&)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
	if (!World) return false;
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Ground = World->SpawnActor<AActor>();
	auto* Floor = NewObject<UBoxComponent>(Ground);
	Ground->SetRootComponent(Floor);
	Ground->AddInstanceComponent(Floor);
	Floor->SetBoxExtent(FVector(5000, 5000, 50));
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Floor->SetCollisionObjectType(ECC_WorldStatic);
	Floor->SetCollisionResponseToAllChannels(ECR_Block);
	Floor->RegisterComponent();
	Ground->SetActorLocation(FVector(0, 0, -50));
	uint64 Frame = GFrameCounter;
	auto Tick = [&](int32 Frames)
	{
		for (int32 I = 0; I < Frames; ++I)
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++Frame);
			World->Tick(LEVELTICK_All, 1.f / 60);
		}
	};
	auto Spawn = [&](float X)
	{
		const FTransform Transform(FVector(X, 0, 200));
		auto* NPC = World->SpawnActorDeferred<ARPGNonPlayerCharacter>(ARPGNonPlayerCharacter::StaticClass(),
			Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		NPC->AutoPossessAI = EAutoPossessAI::Disabled;
		NPC->FinishSpawning(Transform);
		auto* ASC = NPC->GetRPGAbilitySystemComponent();
		ASC->InitAbilityActorInfo(NPC, NPC);
		if (!ASC->GetSet<URPGAttributeSet>()) ASC->AddAttributeSetSubobject(NPC->GetRPGAttributeSet());
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100);
		NPC->GetCombatControlComponent()->InitializeWithAbilitySystem(*ASC);
		NPC->GetCharacterMovement()->bRunPhysicsWithNoController = true;
		NPC->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		return NPC;
	};
	auto* Source = Spawn(-800);
	auto* Damage = NewObject<UGameplayEffect>();
	auto& Mod = Damage->Modifiers.AddDefaulted_GetRef();
	Mod.Attribute = URPGAttributeSet::GetTakeDamageAttribute();
	Mod.ModifierOp = EGameplayModOp::Override;
	Mod.ModifierMagnitude = FScalableFloat(150.f);
	struct FCase { const TCHAR* Skin; int32 FlightFrames; ERPGAirbornePhase Phase; bool bNaturalFall = false; };
	const FCase Cases[] = {
		{TEXT("Guardian"), 14, ERPGAirbornePhase::Airborne},
		{TEXT("Glacer"), 54, ERPGAirbornePhase::Airborne},
		{TEXT("Guardian"), 0, ERPGAirbornePhase::None},
		{TEXT("Guardian"), 0, ERPGAirbornePhase::None, true},
		{TEXT("Glacer"), 84, ERPGAirbornePhase::Downed},
		{TEXT("Glacer"), 144, ERPGAirbornePhase::GettingUp},
	};
	for (const FCase& Case : Cases)
	{
		auto* NPC = Spawn(0);
		auto* Mesh = NPC->GetMesh();
		const FString Path = FString::Printf(TEXT("/Game/Characters/NPC/Gruntling/Enemy_Gruntling_%s/SK_Gruntling_%s.SK_Gruntling_%s"),
			Case.Skin, Case.Skin, Case.Skin);
		auto* Skin = LoadObject<USkeletalMesh>(nullptr, *Path);
		if (!TestNotNull(Path, Skin)) return false;
		Mesh->SetSkeletalMesh(Skin);
		Mesh->SetRelativeLocationAndRotation(FVector(0, 0, -88), FRotator(0, -90, 0));
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Tick(Case.bNaturalFall ? 5 : 60);
		TestEqual(TEXT("Initial fall or settled on floor"), NPC->GetCharacterMovement()->IsFalling(), Case.bNaturalFall);
		auto* Control = NPC->GetCombatControlComponent();
		const auto Collision = Mesh->GetCollisionEnabled();
		const auto* Physics = Mesh->GetPhysicsAsset();
		if (Case.FlightFrames)
		{
			FRPGKnockbackSettings Arc;
			Arc.Distance = 240.f;
			Arc.Height = 180.f;
			Arc.DownDuration = 1.f;
			Arc.GetUpDuration = .6f;
			if (!TestTrue(TEXT("Launch"), Control->ApplyApprovedDamageKnockback(Source,
				FHitResult(NPC, nullptr, NPC->GetActorLocation(), FVector::ForwardVector),
				FGuid::NewGuid(), Arc, FVector::ForwardVector))) return false;
			Tick(Case.FlightFrames);
		}
		TestEqual(TEXT("Phase before lethal hit"), Control->GetAirborneState().Phase, Case.Phase);
		const FVector Before = NPC->GetVelocity();
		auto* ASC = NPC->GetRPGAbilitySystemComponent();
		auto Context = Source->GetRPGAbilitySystemComponent()->MakeEffectContext();
		Context.AddInstigator(Source, Source);
		ASC->ApplyGameplayEffectToSelf(Damage, 1.f, Context);
		TestTrue(TEXT("Death published"), ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death));
		TestFalse(TEXT("Launch effects removed"), Control->GetAirborneState().IsActive());
		if (Case.Phase == ERPGAirbornePhase::Airborne)
		{
			if (!TestTrue(TEXT("Ragdoll started"), Mesh->IsSimulatingPhysics())) return false;
			for (const FName Bone : {FName(TEXT("b_MF_Head")), FName(TEXT("b_MF_Pelvis")),
				FName(TEXT("b_MF_UpperArm_L")), FName(TEXT("b_MF_UpperArm_R")),
				FName(TEXT("b_MF_Foot_L")), FName(TEXT("b_MF_Foot_R"))})
			{
				TestTrue(Bone.ToString(), Mesh->IsSimulatingPhysics(Bone));
			}
			TestTrue(TEXT("No query or pawn blocking"), Mesh->GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly
				&& Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore);
			const FVector After = Mesh->GetPhysicsLinearVelocity();
			TestTrue(TEXT("Ascent or descent preserved"), FMath::Abs(Before.Z - After.Z) < 1.
				&& (Case.FlightFrames < 30 ? After.Z > 0. : After.Z < 0.));
			TestTrue(TEXT("Last blow pushes away"), After.X > Before.X);
			Tick(150);
			const FVector Body = Mesh->GetCenterOfMass();
			TestTrue(TEXT("Body lands above the floor"), !Body.ContainsNaN() && Body.Z > 0. && Body.Z < 100.);
			Control->ResetForAvatarReuse();
		}
		TestFalse(TEXT("No ragdoll on ground or after reset"), Mesh->IsAnySimulatingPhysics());
		TestTrue(TEXT("Original collision and asset"), Mesh->GetCollisionEnabled() == Collision && Mesh->GetPhysicsAsset() == Physics);
		NPC->Destroy();
	}
	return true;
}
#endif
