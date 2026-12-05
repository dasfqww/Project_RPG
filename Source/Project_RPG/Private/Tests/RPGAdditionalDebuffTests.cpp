#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "Attribute/RPGAttributeSet.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Component/Combat/RPGCombatStatusVFXComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/RPGCharacterMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/WorldSettings.h"
#include "DataAsset/StartUpData/DataAsset_NPCStartUpData.h"
#include "Ability/RPGNPCGameplayAbility.h"
#include "Materials/MaterialInterface.h"
#include "Skill/RPGSkillDefinition.h"
#include "UI/Debuffs/RPGDebuffPresentation.h"
#include "Misc/AutomationTest.h"
#include "RPGGameplayTags.h"

struct FRPGAdditionalDebuffTestAccess
{
	static bool Ready(URPGCombatStatusVFXComponent& V)
	{
		if (V.AssetLoad) { V.AssetLoad->CancelHandle(); V.AssetLoad.Reset(); }
		if (V.PoisonAssetLoad) { V.PoisonAssetLoad->CancelHandle(); V.PoisonAssetLoad.Reset(); }
		if (V.AdditionalAssetLoad) { V.AdditionalAssetLoad->CancelHandle(); V.AdditionalAssetLoad.Reset(); }
		V.BurnBody.Reset();
		V.OptionalColdAura.Reset();
		V.OptionalBleedBurst.Reset();
		V.bAssetsReady = V.BodyMesh.LoadSynchronous() && V.MarkerMesh.LoadSynchronous() && V.AdditionalMaterial.LoadSynchronous()
			&& V.PoisonCloudMaterial.LoadSynchronous();
		V.Refresh();
		return V.bAssetsReady;
	}
	static bool Marker(const URPGCombatStatusVFXComponent& V, int32 Index)
	{
		if (Index == 0)
		{
			if (V.PoisonClouds.Num() != 6) return false;
			for (const auto& Cloud : V.PoisonClouds)
				if (!IsValid(Cloud.Get())) return false;
			return true;
		}
		return V.AdditionalMarkers.IsValidIndex(Index) && IsValid(V.AdditionalMarkers[Index].Get());
	}
	static bool Ground(const URPGCombatStatusVFXComponent& V) { return IsValid(V.RootGround.Get()); }
	static bool Spray(const URPGCombatStatusVFXComponent& V) { return IsValid(V.BleedSpray.Get()); }
	static void SetCommonReady(URPGCombatStatusVFXComponent& V, bool bReady) { V.bAssetsReady = bReady; V.Refresh(); }
};

namespace
{
	using Kind = ERPGCombatEffectKind;
	FRPGAdditionalDebuffSettings Settings()
	{
		FRPGAdditionalDebuffSettings S;
		S.Poison.TickDamage = 7; S.Poison.Interval = .5f; S.Poison.Duration = 3.f;
		S.Bleed.TickDamage = 11; S.Bleed.Interval = 1.f; S.Bleed.Duration = 3.f;
		S.SilenceSeconds = 2.f; S.RootSeconds = 2.f;
		return S;
	}
	struct FWorldScope
	{
		UWorld* World = nullptr;
		~FWorldScope() { if (World) RPGTestWorld::Destroy(World); }
		bool Initialize()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()));
			if (!World) return false;
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay(); World->GetWorldSettings()->NotifyBeginPlay();
			auto* Floor = World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Box); Floor->AddInstanceComponent(Box);
			Box->SetBoxExtent(FVector(10000,10000,50));
			Box->SetCollisionProfileName(TEXT("BlockAll")); Box->RegisterComponent();
			Floor->SetActorLocation(FVector(0,0,-50));
			return true;
		}
		ARPGStunTestCharacter* Spawn(FVector Location)
		{
			FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* C = World->SpawnActor<ARPGStunTestCharacter>(Location, FRotator::ZeroRotator, Params);
			if (!C) return nullptr;
			auto* ASC = C->GetRPGAbilitySystemComponent();
			ASC->InitAbilityActorInfo(C,C);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(),100);
			ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(),100);
			C->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			C->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			C->GetCharacterMovement()->MaxWalkSpeed = 400.f;
			return C;
		}
		void Tick(float Seconds, ARPGStunTestCharacter* Moving = nullptr)
		{
			uint64 Frame = GFrameCounter;
			for (int32 Index=0; Index<FMath::CeilToInt(Seconds*60); ++Index)
			{
				TGuardValue<uint64> FrameGuard(GFrameCounter, ++Frame);
				if (Moving) Moving->AddMovementInput(FVector::ForwardVector);
				World->Tick(LEVELTICK_All,1.f/60);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGAdditionalDebuffDataTest,"ProjectRPG.Combat.AdditionalDebuffs.Data",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGAdditionalDebuffDataTest::RunTest(const FString&)
{
	const auto S = Settings();
	FRPGPlayerAbilitySet Player;
	Player.AbilityToGrant = URPGStunTestCombatAbility::StaticClass();
	Player.InputTag = RPGGameplayTags::InputTag_Skill1;
	Player.AdditionalDebuffs = S;
	FGameplayAbilitySpec Spec;
	TestTrue(TEXT("Player grant"), Player.BuildAbilitySpec(1,GetTransientPackage(),Spec));
	const auto Frozen = RPGAdditionalDebuff::GetGrantedSettings(&Spec);
	TestEqual(TEXT("Poison damage"), Frozen.Poison.TickDamage,7);
	TestEqual(TEXT("Bleed damage"), Frozen.Bleed.TickDamage,11);
	TestEqual(TEXT("Silence"), Frozen.SilenceSeconds,2.f);
	TestEqual(TEXT("Root"), Frozen.RootSeconds,2.f);
	auto* NPC = NewObject<UDataAsset_NPCStartUpData>();
	NPC->AttackAdditionalDebuffs.Add(URPGNPCGameplayAbility::StaticClass(),S);
	TestTrue(TEXT("NPC grant"),NPC->BuildAttackAbilitySpec(URPGNPCGameplayAbility::StaticClass(),1,NPC,Spec));
	TestEqual(TEXT("NPC bleed"),RPGAdditionalDebuff::GetGrantedSettings(&Spec).Bleed.TickDamage,11);
	auto* Definition = NewObject<URPGSkillDefinition>();
	Definition->AdditionalDebuffs = S;
	FRPGSkillRuntimeSpec Runtime;
	Definition->BuildRuntimeSpec(nullptr,FRPGSkillSaveData(),Runtime);
	TestEqual(TEXT("Skill frozen poison"),Runtime.AdditionalDebuffs.Poison.TickDamage,7);
	Runtime.Reset();
	TestEqual(TEXT("No stale skill poison"),Runtime.AdditionalDebuffs.Poison.TickDamage,0);
	Player.AdditionalDebuffs.RootSeconds = -1.f;
	TestFalse(TEXT("Invalid duration rejected"),Player.BuildAbilitySpec(1,GetTransientPackage(),Spec));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGAdditionalDebuffLifetimeTest,"ProjectRPG.Combat.AdditionalDebuffs.LifetimeAndControl",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRPGAdditionalDebuffLifetimeTest::RunTest(const FString&)
{
	FWorldScope W;
	if (!W.Initialize()) return false;
	auto* Source = W.Spawn(FVector(-300,0,100));
	auto* Target = W.Spawn(FVector(0,0,100));
	if (!Source || !Target) return false;
	auto* ASC = Target->GetRPGAbilitySystemComponent();
	auto* C = Target->GetCombatControlComponent();
	auto* VFX = Target->FindComponentByClass<URPGCombatStatusVFXComponent>();
	if (!VFX || !TestTrue(TEXT("Persistent material loaded"),FRPGAdditionalDebuffTestAccess::Ready(*VFX))) return false;
	W.Tick(.2f);
	const FHitResult Hit(Target,nullptr,Target->GetActorLocation(),FVector::ForwardVector);
	const auto S = Settings();
	const auto Receipt = FGuid::NewGuid();
	const auto Apply = [&](Kind K, FGuid Id) {return C->ApplyApprovedDamageAdditionalDebuff(Source,Hit,Id,K,S);};
	const auto Group = FGameplayTag::RequestGameplayTag(TEXT("Shared.Immunity.StatusEffects"));
	ASC->AddLooseGameplayTag(Group);
	for (auto K : RPGAdditionalDebuff::Kinds)
		TestFalse(TEXT("Group immunity rejects additional status"),Apply(K,FGuid::NewGuid()).IsValid());
	ASC->RemoveLooseGameplayTag(Group);
	for (auto K : RPGAdditionalDebuff::Kinds)
	{
		if (K == Kind::Poison) FRPGAdditionalDebuffTestAccess::SetCommonReady(*VFX,false);
		TestTrue(TEXT("Approved status"),Apply(K,Receipt).IsValid());
		TestFalse(TEXT("Duplicate receipt"),Apply(K,Receipt).IsValid());
		if (K == Kind::Poison)
		{
			TestTrue(TEXT("Poison can appear while other assets load"),FRPGAdditionalDebuffTestAccess::Marker(*VFX,0));
			FRPGAdditionalDebuffTestAccess::SetCommonReady(*VFX,true);
		}
	}
	TestTrue(TEXT("Burn retains separate ownership"),C->ApplyApprovedDamageBurn(Source,Hit,Receipt,S.Poison).IsValid());
	C->CleanseBurns();
	TestTrue(TEXT("Burn cleanse preserves poison"),ASC->HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(Kind::Poison)));
	for (int32 I : {0,2,3}) TestTrue(TEXT("Separate persistent visual"),FRPGAdditionalDebuffTestAccess::Marker(*VFX,I));
	TestFalse(TEXT("Bleed has no persistent mark"),FRPGAdditionalDebuffTestAccess::Marker(*VFX,1));
	TestFalse(TEXT("No spray before damage"),FRPGAdditionalDebuffTestAccess::Spray(*VFX));
	TestTrue(TEXT("Root ground anchors"),FRPGAdditionalDebuffTestAccess::Ground(*VFX));
	TestEqual(TEXT("Root blocks voluntary movement"),Target->GetCharacterMovement()->GetMaxSpeed(),0.f);
	TestFalse(TEXT("Root blocks jump"),Target->GetCharacterMovement()->CanAttemptJump());
	FGameplayAbilitySpec Skill(URPGStunTestCombatAbility::StaticClass(),1);
	Skill.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_Skill1);
	const auto SkillHandle = ASC->GiveAbility(Skill);
	TestFalse(TEXT("Silence blocks skill"),ASC->TryActivateAbility(SkillHandle));
	FGameplayAbilitySpec QuickSkill(URPGStunTestCombatAbility::StaticClass(),1);
	QuickSkill.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_QuickSkill_8);
	const auto QuickSkillHandle = ASC->GiveAbility(QuickSkill);
	TestFalse(TEXT("Silence blocks quick skill slot"),ASC->TryActivateAbility(QuickSkillHandle));
	FGameplayAbilitySpec Basic(URPGStunTestCombatAbility::StaticClass(),1);
	Basic.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_LightAttack_GreatSword);
	const auto BasicHandle = ASC->GiveAbility(Basic);
	TestTrue(TEXT("Basic attack remains available"),ASC->TryActivateAbility(BasicHandle));
	ASC->CancelAbilityHandle(BasicHandle);
	const uint32 Pulse = C->GetBleedPulse();
	const double RootedX = Target->GetActorLocation().X;
	W.Tick(1.15f,Target);
	TestTrue(TEXT("Root stops actual movement"),FMath::Abs(Target->GetActorLocation().X-RootedX)<1.f);
	TestEqual(TEXT("Poison + bleed tick"),ASC->GetNumericAttribute(URPGAttributeSet::GetCurrentHealthAttribute()),75.f);
	TestEqual(TEXT("Bleed pulse after health loss"),C->GetBleedPulse(),Pulse+1);
	TestTrue(TEXT("A real bleed tick produces the spray"),FRPGAdditionalDebuffTestAccess::Spray(*VFX));
	TestTrue(TEXT("HUD includes all 4 durations"),RPGDebuffPresentation::Read(ASC,W.World->GetTimeSeconds()).Num()==4);
	const auto ExtraPoison = Apply(Kind::Poison,FGuid::NewGuid());
	TestTrue(TEXT("Independent poison stack"),ExtraPoison.IsValid());
	C->CleanseAdditionalDebuff(Kind::Poison);
	TestFalse(TEXT("Poison removed"),ASC->HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(Kind::Poison)));
	TestFalse(TEXT("Poison visual removed"),FRPGAdditionalDebuffTestAccess::Marker(*VFX,0));
	TestTrue(TEXT("Bleed survives separate cleanse"),ASC->HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(Kind::Bleed)));
	W.Tick(.45f);
	TestFalse(TEXT("Blood spray ends between ticks"),FRPGAdditionalDebuffTestAccess::Spray(*VFX));
	ASC->AddLooseGameplayTag(RPGAdditionalDebuff::ImmunityTag(Kind::Poison));
	TestFalse(TEXT("Leaf immunity"),Apply(Kind::Poison,FGuid::NewGuid()).IsValid());
	ASC->RemoveLooseGameplayTag(RPGAdditionalDebuff::ImmunityTag(Kind::Poison));
	W.Tick(.55f);
	TestFalse(TEXT("Root expired"),RPGAdditionalDebuff::IsRooted(Target));
	TestTrue(TEXT("Movement restored"),Target->GetCharacterMovement()->GetMaxSpeed()>0.f);
	TestTrue(TEXT("Skill restored"),ASC->TryActivateAbility(SkillHandle));
	TestFalse(TEXT("Ground anchors removed"),FRPGAdditionalDebuffTestAccess::Ground(*VFX));
	W.Tick(.25f,Target);
	TestTrue(TEXT("Movement resumes after root expires"),Target->GetActorLocation().X>RootedX+1.f);
	for (auto K : RPGAdditionalDebuff::Kinds)
		TestTrue(TEXT("Status can be applied after expiry or cleanse"),Apply(K,FGuid::NewGuid()).IsValid());
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(),0.f);
	for (auto K : RPGAdditionalDebuff::Kinds)
		TestFalse(TEXT("Death clears status"),ASC->HasMatchingGameplayTag(RPGAdditionalDebuff::StatusTag(K)));
	TestFalse(TEXT("Death clears blood spray"),FRPGAdditionalDebuffTestAccess::Spray(*VFX));
	return true;
}
#endif
