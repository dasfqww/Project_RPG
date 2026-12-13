#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGElementSpellAbility.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Components/BoxComponent.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "InputMappingContext.h"
#include "Misc/PackageName.h"
#include "RPGSharedTags.h"
#include "Tests/RPGCombatControlTestFixture.h"
#include "Tests/RPGElementalistFixture.h"
#include "Tests/RPGSpearShieldTestWorld.h"

namespace RPGElementalistTest
{
	struct FSpellWorld : FRPGSpearShieldTestWorld
	{
		FGameplayAbilitySpecHandle Handle;
		FGameplayTag Input;
		bool bInstalled = false;

		bool Prepare(FAutomationTestBase& Test, UClass* Ability, const TCHAR* Spell, const FKey& Key)
		{
			if (!Initialize(Test)) return false;
			auto* Floor = World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Box);
			Floor->AddInstanceComponent(Box);
			Box->InitBoxExtent(FVector(2000, 2000, 50));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->RegisterComponent();
			Floor->SetActorLocation(FVector(0, 0, -50));
			auto* BP = LoadClass<ARPGPlayer>(nullptr, TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
			if (!Test.TestNotNull(TEXT("Player mesh defaults"), BP)) return false;
			Player->GetMesh()->SetRelativeTransform(BP->GetDefaultObject<ARPGPlayer>()->GetMesh()->GetRelativeTransform());
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			Tick(90);
			if (!Test.TestTrue(TEXT("Caster landed"), Player->GetCharacterMovement()->IsMovingOnGround())) return false;
			auto* Weapon = Equip(Test, TEXT("DA_Item_TrainingStaff"));
			if (!Weapon) return false;
			const auto* Spec = ASC->FindAbilitySpecFromClass(Ability);
			Input = FGameplayTag::RequestGameplayTag(FName(FString(TEXT("InputTag.")) + Spell));
			if (!Test.TestTrue(TEXT("Equipped staff grants the spell and its input"),
				Spec && Spec->SourceObject.Get() == Weapon && Spec->GetDynamicSpecSourceTags().HasTagExact(Input))) return false;
			Handle = Spec->Handle;
			const auto* Context = Weapon->PlayerWeaponData.WeaponInputMappingContext.Get();
			auto* Config = LoadObject<UDataAsset_InputConfig>(nullptr,
				TEXT("/Game/Blueprints/Character/Player/Input/DA_InputConfig.DA_InputConfig"));
			if (!Test.TestTrue(TEXT("Key is mapped to the tagged action"), Config && Context &&
				Context->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Mapping)
				{
					return Mapping.Key == Key && Mapping.Action && Mapping.Action == Config->FindInputActionByTag(Input);
				}))) return false;
			bInstalled = FPackageName::DoesPackageExist(FString(TEXT("/Game/LocalRPGAnimations/Elementalist/Attack/AM_")) + Spell);
			const auto Silence = RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Silence);
			ASC->AddLooseGameplayTag(Silence);
			Tap(Input);
			Test.TestFalse(TEXT("Cannot cast while silenced"), Active());
			ASC->RemoveLooseGameplayTag(Silence);
			return true;
		}

		void Tap(FGameplayTag Tag)
		{
			ASC->OnAbilityInputPressed(Tag);
			ASC->OnAbilityInputReleased(Tag);
		}

		bool Active() const
		{
			const auto* Spec = ASC->FindAbilitySpecFromHandle(Handle);
			return Spec && Spec->IsActive();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFrostWaveTest, "ProjectRPG.Combat.Elementalist.FrostWave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFrostWaveTest::RunTest(const FString&)
{
	RPGElementalistTest::FSpellWorld F;
	if (!F.Prepare(*this, URPGFrostWaveAbility::StaticClass(), TEXT("FrostWave"), EKeys::RightMouseButton)) return false;
	auto* Behind = RPGElementalistTest::SpawnTarget(*F.Player, -300.);
	auto* Far = RPGElementalistTest::SpawnTarget(*F.Player, 620.);
	auto* Enemy = F.World->SpawnActor<ARPGStunTestCharacter>(F.Player->GetActorLocation() + FVector(230, 0, 0), FRotator::ZeroRotator);
	auto* Controller = F.World->SpawnActor<AAIController>();
	if (!Behind || !Far || !Enemy || !Controller) return false;
	Controller->SetGenericTeamId(FGenericTeamId(1));
	Controller->Possess(Enemy);
	auto* ASC = Enemy->GetRPGAbilitySystemComponent();
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetDefenseAttribute(), 1.f);
	auto* Control = Enemy->GetCombatControlComponent();
	auto* Move = Enemy->GetCharacterMovement();
	Move->MaxWalkSpeed = 400.f;
	F.Tick(30);
	const float Speed = Move->GetMaxSpeed();
	F.Tap(F.Input);
	if (!TestEqual(TEXT("Wave requires its montage"), F.Active(), F.bInstalled)) return false;
	F.Tick(90);
	if (!F.bInstalled)
	{
		TestEqual(TEXT("No fallback wave"), Enemy->GetRPGAttributeSet()->GetCurrentHealth(), 100.f);
		TestFalse(TEXT("No fallback control"), Control->GetSlowPresentationState().bActive);
		return !HasAnyErrors();
	}
	TestEqual(TEXT("Front hit"), Enemy->GetRPGAttributeSet()->GetCurrentHealth(), 85.f);
	TestEqual(TEXT("Wave reaches behind"), Behind->Attributes()->GetCurrentHealth(), 985.f);
	TestEqual(TEXT("Out of radius"), Far->Attributes()->GetCurrentHealth(), 1000.f);
	TestTrue(TEXT("Slow limits actual movement"), Speed > 0.f && FMath::IsNearlyEqual(Move->GetMaxSpeed(), .6f * Speed, .1f));
	TestTrue(TEXT("Slow status reports 40 percent"), FMath::IsNearlyEqual(Control->GetSlowPresentationState().Percent, 40.f, .01f));
	F.Tick(60);
	F.Tap(F.Input);
	TestFalse(TEXT("Wave cannot bypass cooldown"), F.Active());
	F.Tick(150);
	TestFalse(TEXT("Slow expires"), Control->GetSlowPresentationState().bActive);
	TestEqual(TEXT("Movement restored"), Move->GetMaxSpeed(), Speed);
	Control->SetDefaultSlowImmunity(true);
	F.Tap(F.Input);
	if (!TestTrue(TEXT("Cooldown elapsed"), F.Active())) return false;
	F.Tick(90);
	TestEqual(TEXT("Control immunity still allows damage"), Enemy->GetRPGAttributeSet()->GetCurrentHealth(), 70.f);
	TestFalse(TEXT("Control immunity prevents slow"), Control->GetSlowPresentationState().bActive);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGFireZoneTest, "ProjectRPG.Combat.Elementalist.FireZone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGFireZoneTest::RunTest(const FString&)
{
	RPGElementalistTest::FSpellWorld F;
	if (!F.Prepare(*this, URPGFireZoneAbility::StaticClass(), TEXT("FireZone"), EKeys::X)) return false;
	auto* Stationary = RPGElementalistTest::SpawnTarget(*F.Player, 600.);
	auto* Escaping = RPGElementalistTest::SpawnTarget(*F.Player, 720.);
	auto* Outside = RPGElementalistTest::SpawnTarget(*F.Player, 220.);
	if (!Stationary || !Escaping || !Outside) return false;
	// A visible pawn on the aiming ray is not world cover.
	CastChecked<UCapsuleComponent>(Outside->GetRootComponent())->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	F.Tap(F.Input);
	if (!TestEqual(TEXT("Zone requires its montage"), F.Active(), F.bInstalled)) return false;
	for (int32 Frame = 0; Frame < 120 && Stationary->Attributes()->GetCurrentHealth() == 1000.f; ++Frame) F.Tick(1);
	Escaping->SetActorLocation(F.Player->GetActorLocation() + FVector(1100, 0, 0));
	F.Tick(240);
	TestEqual(TEXT("Four ticks in place"), Stationary->Attributes()->GetCurrentHealth(), F.bInstalled ? 960.f : 1000.f);
	TestEqual(TEXT("Leaving the zone stops later ticks"), Escaping->Attributes()->GetCurrentHealth(), F.bInstalled ? 990.f : 1000.f);
	TestEqual(TEXT("Between player and zone"), Outside->Attributes()->GetCurrentHealth(), 1000.f);
	if (!F.bInstalled) return !HasAnyErrors();
	F.Tick(150);
	F.Tap(F.Input);
	if (!TestTrue(TEXT("Second zone starts"), F.Active())) return false;
	for (int32 Frame = 0; Frame < 120 && Stationary->Attributes()->GetCurrentHealth() == 960.f; ++Frame) F.Tick(1);
	if (!TestEqual(TEXT("First tick of second zone"), Stationary->Attributes()->GetCurrentHealth(), 950.f)
		|| !F.Equip(*this, TEXT("DA_Item_TrainingSpearShield"))) return false;
	F.Tick(240);
	TestNull(TEXT("Weapon switch removes grant"), F.ASC->FindAbilitySpecFromHandle(F.Handle));
	TestEqual(TEXT("Weapon switch retires persistent damage"), Stationary->Attributes()->GetCurrentHealth(), 950.f);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGIceSpearTest, "ProjectRPG.Combat.Elementalist.IceSpear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGIceSpearTest::RunTest(const FString&)
{
	RPGElementalistTest::FSpellWorld F;
	if (!F.Prepare(*this, URPGIceSpearAbility::StaticClass(), TEXT("IceSpear"), EKeys::LeftShift)) return false;
	auto* First = RPGElementalistTest::SpawnTarget(*F.Player, 350.);
	auto* Second = RPGElementalistTest::SpawnTarget(*F.Player, 1200.);
	auto* Far = RPGElementalistTest::SpawnTarget(*F.Player, 1750.);
	auto* Side = RPGElementalistTest::SpawnTarget(*F.Player, 700.);
	if (!First || !Second || !Far || !Side) return false;
	CastChecked<UCapsuleComponent>(First->GetRootComponent())->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Side->SetActorLocation(Side->GetActorLocation() + FVector(0, 230, 0));
	F.Tap(F.Input);
	if (!TestEqual(TEXT("Spear requires its montage"), F.Active(), F.bInstalled)) return false;
	if (F.bInstalled) F.ASC->CancelAbilityHandle(F.Handle);
	F.Tick(240);
	TestEqual(TEXT("No release if missing or cancelled"), First->Attributes()->GetCurrentHealth(), 1000.f);
	if (!F.bInstalled) return !HasAnyErrors();
	F.Tap(F.Input);
	F.Tap(F.Input);
	F.Tick(150);
	TestEqual(TEXT("Single strike"), First->Attributes()->GetCurrentHealth(), 950.f);
	TestEqual(TEXT("Pierces second target"), Second->Attributes()->GetCurrentHealth(), 950.f);
	TestEqual(TEXT("Stops at max range"), Far->Attributes()->GetCurrentHealth(), 1000.f);
	TestEqual(TEXT("Excludes off-axis target"), Side->Attributes()->GetCurrentHealth(), 1000.f);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGElementFusionTest, "ProjectRPG.Combat.Elementalist.Fusion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGElementFusionTest::RunTest(const FString&)
{
	RPGElementalistTest::FSpellWorld F;
	if (!F.Prepare(*this, URPGIceSpearAbility::StaticClass(), TEXT("IceSpear"), EKeys::LeftShift)) return false;
	auto* Target = RPGElementalistTest::SpawnTarget(*F.Player, 600.);
	auto* Adjacent = RPGElementalistTest::SpawnTarget(*F.Player, 600.);
	if (!Target || !Adjacent) return false;
	Adjacent->SetActorLocation(Target->GetActorLocation() + FVector(0, 180, 0));
	const auto Fire = RPGGameplayTags::InputTag_LightAttack_GreatSword.GetTag();
	const bool bBolt = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Elementalist/Attack/AM_FireBolt"));
	auto Cast = [&](FGameplayTag Tag)
	{
		F.Tap(Tag);
		F.Tick(150);
	};
	Cast(F.Input);
	Cast(Fire);
	Cast(Fire);
	TestEqual(TEXT("Cold then fire arms the next impact"), 1000.f - Target->Attributes()->GetCurrentHealth(),
		(F.bInstalled ? 50.f : 0.f) + (bBolt ? 50.f : 0.f) + (F.bInstalled && bBolt ? 20.f : 0.f));
	TestEqual(TEXT("Explosion reaches a nearby enemy"), Adjacent->Attributes()->GetCurrentHealth(),
		F.bInstalled && bBolt ? 980.f : 1000.f);
	if (!F.bInstalled || !bBolt) return !HasAnyErrors();
	Cast(Fire);
	TestEqual(TEXT("Fusion consumed exactly once"), Target->Attributes()->GetCurrentHealth(), 855.f);
	TestEqual(TEXT("No repeated burst"), Adjacent->Attributes()->GetCurrentHealth(), 980.f);
	F.Tick(510);
	Cast(F.Input);
	Cast(Fire);
	F.Tick(510);
	Cast(Fire);
	TestEqual(TEXT("Primed fusion expires"), Target->Attributes()->GetCurrentHealth(), 755.f);
	TestEqual(TEXT("Expired fusion cannot hit nearby enemies"), Adjacent->Attributes()->GetCurrentHealth(), 980.f);
	return !HasAnyErrors();
}

#endif
