#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Component/Combat/RPGCombatStatusVFXComponent.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

struct FRPGCombatStatusVFXTestAccess
{
	static bool Ready(URPGCombatStatusVFXComponent& V)
	{
		// The marker lifecycle can be observed in an isolated game world without
		// particle rendering or waiting on the asynchronous asset preload.
		if (V.AssetLoad) { V.AssetLoad->CancelHandle(); V.AssetLoad.Reset(); }
		V.BurnBody.Reset();
		V.OptionalColdAura.Reset();
		const bool bLoaded = V.MarkerMesh.LoadSynchronous() && V.MarkerMaterial.LoadSynchronous()
			&& V.BodyMesh.LoadSynchronous() && V.BodyMaterial.LoadSynchronous();
		V.bAssetsReady = true;
		V.Refresh();
		return bLoaded;
	}
	static UStaticMeshComponent* Defense(const URPGCombatStatusVFXComponent& V) { return V.DefenseMarker.Get(); }
	static UStaticMeshComponent* Vulnerability(const URPGCombatStatusVFXComponent& V) { return V.VulnerabilityMarker.Get(); }
	static UStaticMeshComponent* Slow(const URPGCombatStatusVFXComponent& V) { return V.SlowMarker.Get(); }
	static void Refresh(URPGCombatStatusVFXComponent& V) { V.Refresh(); }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGStatusVFXClockTest, "ProjectRPG.Combat.StatusVFX.Clock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGStatusVFXClockTest::RunTest(const FString&)
{
	using namespace RPGStatusVFX;
	TestTrue(TEXT("Active and same recovery"), IsCurrent(true, 2, 2, 10., 5.));
	TestFalse(TEXT("Expired"), IsCurrent(true, 2, 2, 5., 5.));
	TestFalse(TEXT("Inactive"), IsCurrent(false, 2, 2, 10., 5.));
	TestFalse(TEXT("Old recovery"), IsCurrent(true, 1, 2, 10., 5.));
	return true;
}

namespace
{
	struct FStatusVFXWorld
	{
		UWorld* World = nullptr;
		~FStatusVFXWorld() { if (World) RPGTestWorld::Destroy(World); }
		bool Initialize()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
			if (!World) return false;
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			return true;
		}
		ARPGStunTestCharacter* Spawn()
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* C = World->SpawnActor<ARPGStunTestCharacter>(Params);
			if (!C) return nullptr;
			auto* ASC = C->GetRPGAbilitySystemComponent();
			ASC->InitAbilityActorInfo(C, C);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetDefenseAttribute(), 10.f);
			return C;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGStatusVFXMarkersTest, "ProjectRPG.Combat.StatusVFX.AuthoritativeMarkerLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRPGStatusVFXMarkersTest::RunTest(const FString&)
{
	FStatusVFXWorld Scope;
	if (!Scope.Initialize()) return false;
	auto* Source = Scope.Spawn();
	auto* Target = Scope.Spawn();
	if (!Source || !Target) return false;
	auto* V = Target->FindComponentByClass<URPGCombatStatusVFXComponent>();
	if (!TestNotNull(TEXT("Native shared character VFX component"), V)) return false;
	if (!TestTrue(TEXT("Marker assets load"), FRPGCombatStatusVFXTestAccess::Ready(*V))) return false;
	auto* C = Target->GetCombatControlComponent();
	TestFalse(TEXT("Hit-reaction stagger is not observed"), C->OnStaggerStateChanged.GetAllObjects().Contains(V));
	TestFalse(TEXT("Hit-reaction knockback is not observed"), C->OnKnockbackStateChanged.GetAllObjects().Contains(V));
	TestFalse(TEXT("Hit-reaction airborne is not observed"), C->OnAirborneStateChanged.GetAllObjects().Contains(V));
	const FHitResult Hit(Target, nullptr, Target->GetActorLocation(), FVector::ForwardVector);
	FRPGDefenseReductionSettings D; D.Percent = 20.f; D.Duration = 5.f;
	FRPGDamageTakenIncreaseSettings A; A.Percent = 25.f; A.Duration = 5.f;
	FRPGSlowSettings S; S.Percent = 30.f; S.Duration = 5.f;
	const auto First = C->ApplyApprovedDamageDefenseReduction(Source, Hit, FGuid::NewGuid(), D);
	TestTrue(TEXT("Defense GE approved"), First.IsValid());
	auto* Marker = FRPGCombatStatusVFXTestAccess::Defense(*V);
	TestNotNull(TEXT("Defense mark created"), Marker);
	const auto Second = C->ApplyApprovedDamageDefenseReduction(Source, Hit, FGuid::NewGuid(), D);
	TestTrue(TEXT("Defense stack approved"), Second.IsValid());
	TestTrue(TEXT("One marker for two effects"), Marker == FRPGCombatStatusVFXTestAccess::Defense(*V));
	TestTrue(TEXT("One stack removed"), C->RemoveOwnedDefenseReduction(First));
	TestTrue(TEXT("Remaining stack keeps marker"), Marker == FRPGCombatStatusVFXTestAccess::Defense(*V));
	const auto Taken = C->ApplyApprovedDamageTakenIncrease(Source, Hit, FGuid::NewGuid(), A);
	TestTrue(TEXT("Vulnerability GE approved"), Taken.IsValid());
	auto* Curse = FRPGCombatStatusVFXTestAccess::Vulnerability(*V);
	if (!TestNotNull(TEXT("Separate red marker"), Curse) || !Marker) return false;
	TestTrue(TEXT("Curse occupies a higher band than shield"), Curse->Bounds.Origin.Z > Marker->Bounds.Origin.Z);
	TestTrue(TEXT("Shield orbits outside the curse"), Marker->Bounds.BoxExtent.X > Curse->Bounds.BoxExtent.X);
	auto* ShieldMat = Cast<UMaterialInstanceDynamic>(Marker->GetMaterial(0));
	auto* CurseMat = Cast<UMaterialInstanceDynamic>(Curse->GetMaterial(0));
	if (!TestNotNull(TEXT("Shield material instance"), ShieldMat) || !TestNotNull(TEXT("Curse material instance"), CurseMat)) return false;
	TestEqual(TEXT("Fractured shield silhouette"), ShieldMat->K2_GetScalarParameterValue(TEXT("Vulnerability")), 0.f);
	TestEqual(TEXT("Inward curse silhouette"), CurseMat->K2_GetScalarParameterValue(TEXT("Vulnerability")), 1.f);
	const auto Slow = C->ApplyApprovedDamageSlow(Source, Hit, FGuid::NewGuid(), S);
	TestTrue(TEXT("Slow GE approved"), Slow.IsValid());
	TestNotNull(TEXT("Separate cyan marker"), FRPGCombatStatusVFXTestAccess::Slow(*V));
	C->CleanseDefenseReductions();
	TestNull(TEXT("Cleanse removes defense mark"), FRPGCombatStatusVFXTestAccess::Defense(*V));
	TestNotNull(TEXT("Other condition survives cleanse"), FRPGCombatStatusVFXTestAccess::Vulnerability(*V));
	Target->GetRPGAbilitySystemComponent()->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 0.f);
	FRPGCombatStatusVFXTestAccess::Refresh(*V);
	TestNull(TEXT("Death removes vulnerability"), FRPGCombatStatusVFXTestAccess::Vulnerability(*V));
	TestNull(TEXT("Death removes slow"), FRPGCombatStatusVFXTestAccess::Slow(*V));
	return true;
}
#endif
