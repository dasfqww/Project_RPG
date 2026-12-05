#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "Attribute/RPGAttributeSet.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Combat/RPGCombatStatusVFXComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayEffect/RPGBurnEffect.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"

struct FRPGCleanseTestAccess
{
	static bool SuppressRendering(URPGCombatStatusVFXComponent& V)
	{
		if (V.CleanseAssetLoad) { V.CleanseAssetLoad->CancelHandle(); V.CleanseAssetLoad.Reset(); }
		const bool bLoaded = V.CleanseVisual.LoadSynchronous() != nullptr && V.CleanseMaterial.LoadSynchronous() != nullptr;
		// Retain the pending event for assertions in a NullRHI test world.
		V.CleanseVisual.Reset(); V.CleanseMaterial.Reset();
		return bLoaded;
	}
	static double Pending(const URPGCombatStatusVFXComponent& V) { return V.PendingCleanseTime; }
	static bool RestoreFlash(URPGCombatStatusVFXComponent& V)
	{
		V.CleanseMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Effects/CombatStatusVFX/M_CleanseBurst.M_CleanseBurst")));
		return V.CleanseMaterial.LoadSynchronous()!=nullptr && V.MarkerMesh.LoadSynchronous()!=nullptr;
	}
	static bool HasFlash(const URPGCombatStatusVFXComponent& V)
	{
		return IsValid(V.CleanseGround.Get()) && IsValid(V.CleanseSparks.Get());
	}
};

namespace
{
	struct FCleanseWorld
	{
		UWorld* World = nullptr;
		~FCleanseWorld() { if (World) RPGTestWorld::Destroy(World); }
		bool Start()
		{
			World=UWorld::CreateWorld(EWorldType::Game,false,MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass()));
			if (!World) return false;
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay(); World->GetWorldSettings()->NotifyBeginPlay();
			return true;
		}
		ARPGStunTestCharacter* Spawn(FVector Location)
		{
			FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* C=World->SpawnActor<ARPGStunTestCharacter>(Location,FRotator::ZeroRotator,Params);
			if (!C) return nullptr;
			auto* ASC=C->GetRPGAbilitySystemComponent();
			ASC->InitAbilityActorInfo(C,C);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(),1000.f);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(),1000.f);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetDefenseAttribute(),10.f);
			return C;
		}
		void Tick(float Seconds)
		{
			uint64 Frame=GFrameCounter;
			for (int32 I=0; I<FMath::CeilToInt(Seconds*60.f); ++I)
			{
				TGuardValue<uint64> Guard(GFrameCounter,++Frame);
				World->Tick(LEVELTICK_All,1.f/60.f);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGCleanseTest,"ProjectRPG.Combat.Cleanse.OwnershipAndPresentation",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGCleanseTest::RunTest(const FString&)
{
	FCleanseWorld Scope;
	if (!Scope.Start()) return false;
	auto* Source=Scope.Spawn(FVector(-300,0,100));
	auto* Target=Scope.Spawn(FVector(0,0,100));
	if (!Source || !Target) return false;
	auto* ASC=Target->GetRPGAbilitySystemComponent();
	auto* Control=Target->GetCombatControlComponent();
	auto* VFX=Target->FindComponentByClass<URPGCombatStatusVFXComponent>();
	if (!VFX || !TestTrue(TEXT("Cleanse Niagara asset loads"),FRPGCleanseTestAccess::SuppressRendering(*VFX))) return false;
	TestEqual(TEXT("No statuses to cleanse"),Control->CleanseDebuffs(),0);
	TestTrue(TEXT("No presentation for empty cleanse"),FRPGCleanseTestAccess::Pending(*VFX)<0.);

	const FHitResult Hit(Target,nullptr,Target->GetActorLocation(),FVector::ForwardVector);
	const FGuid Receipt=FGuid::NewGuid();
	FRPGSlowSettings Slow; Slow.Percent=25.f;
	FRPGBurnSettings Burn; Burn.TickDamage=1;
	FRPGDefenseReductionSettings Defense; Defense.Percent=20.f;
	FRPGDamageTakenIncreaseSettings Damage; Damage.Percent=25.f;
	FRPGAdditionalDebuffSettings Added;
	Added.Poison.TickDamage=1; Added.Bleed.TickDamage=1; Added.SilenceSeconds=3.f; Added.RootSeconds=3.f;
	TArray<FActiveGameplayEffectHandle> Owned;
	Owned.Add(Control->ApplyApprovedDamageStun(Source,Hit,Receipt,3.f));
	Owned.Add(Control->ApplyApprovedDamageSlow(Source,Hit,Receipt,Slow));
	Owned.Add(Control->ApplyApprovedDamageBurn(Source,Hit,Receipt,Burn));
	Owned.Add(Control->ApplyApprovedDamageDefenseReduction(Source,Hit,Receipt,Defense));
	Owned.Add(Control->ApplyApprovedDamageTakenIncrease(Source,Hit,Receipt,Damage));
	for (auto Kind : RPGAdditionalDebuff::Kinds)
		Owned.Add(Control->ApplyApprovedDamageAdditionalDebuff(Source,Hit,Receipt,Kind,Added));
	for (auto Handle : Owned) TestTrue(TEXT("Each approved debuff is active"),Handle.IsValid());

	auto ForeignContext=ASC->MakeEffectContext();
	ForeignContext.AddSourceObject(Source);
	FGameplayEffectSpec ForeignSpec(GetDefault<URPGBurnEffect>(),ForeignContext,1.f);
	ForeignSpec.SetDuration(30.f,true);
	const auto Foreign=ASC->ApplyGameplayEffectSpecToSelf(ForeignSpec);
	TestTrue(TEXT("Foreign status present"),Foreign.IsValid());

	Scope.Tick(.10f);
	TestEqual(TEXT("All nine owned debuffs cleansed"),Control->CleanseDebuffs(),9);
	for (auto Handle : Owned) TestNull(TEXT("Owned effect removed"),ASC->GetActiveGameplayEffect(Handle));
	TestNotNull(TEXT("Foreign GE survives"),ASC->GetActiveGameplayEffect(Foreign));
	TestTrue(TEXT("Successful cleanse publishes presentation"),FRPGCleanseTestAccess::Pending(*VFX)>=0.);
	const double EventTime=FRPGCleanseTestAccess::Pending(*VFX);
	Scope.Tick(.1f);
	TestEqual(TEXT("Repeated empty cleanse"),Control->CleanseDebuffs(),0);
	TestEqual(TEXT("Empty cleanse does not replay event"),FRPGCleanseTestAccess::Pending(*VFX),EventTime);
	Scope.Tick(1.1f);
	TestTrue(TEXT("Expired pending event discarded"),FRPGCleanseTestAccess::Pending(*VFX)<0.);
	ASC->RemoveActiveGameplayEffect(Foreign);

	FRPGSlowSettings Short; Short.Percent=20.f; Short.Duration=.2f;
	TestTrue(TEXT("Natural expiry stimulus"),Control->ApplyApprovedDamageSlow(Source,Hit,FGuid::NewGuid(),Short).IsValid());
	Scope.Tick(.6f);
	TestTrue(TEXT("Natural expiry creates no cleanse event"),FRPGCleanseTestAccess::Pending(*VFX)<0.);

	const auto First=Control->ApplyApprovedDamageAdditionalDebuff(Source,Hit,FGuid::NewGuid(),ERPGCombatEffectKind::Poison,Added);
	const auto Second=Control->ApplyApprovedDamageAdditionalDebuff(Source,Hit,FGuid::NewGuid(),ERPGCombatEffectKind::Root,Added);
	TestTrue(TEXT("Two independent statuses"),First.IsValid() && Second.IsValid());
	TestEqual(TEXT("Selectable cleanse"),Control->CleanseDebuff(ERPGCombatEffectKind::Poison),1);
	TestNull(TEXT("Chosen effect removed"),ASC->GetActiveGameplayEffect(First));
	TestNotNull(TEXT("Other control remains"),ASC->GetActiveGameplayEffect(Second));
	Control->ResetForAvatarReuse();
	TestTrue(TEXT("Reset invalidates pending presentation"),FRPGCleanseTestAccess::Pending(*VFX)<0.);
	TestTrue(TEXT("Shipped purification flash loads"),FRPGCleanseTestAccess::RestoreFlash(*VFX));
	TestTrue(TEXT("Flash stimulus"),Control->ApplyApprovedDamageSlow(Source,Hit,FGuid::NewGuid(),Slow).IsValid());
	TestEqual(TEXT("Flash cleanse"),Control->CleanseDebuffs(),1);
	TestTrue(TEXT("Two transient purification layers"),FRPGCleanseTestAccess::HasFlash(*VFX));
	Scope.Tick(1.3f);
	TestFalse(TEXT("Purification layers self-remove"),FRPGCleanseTestAccess::HasFlash(*VFX));
	return true;
}
#endif
