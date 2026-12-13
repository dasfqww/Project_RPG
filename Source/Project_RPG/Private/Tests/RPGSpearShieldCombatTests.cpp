#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Animation/AnimMontage.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Component/Combat/RPGJustGuardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Item/RPGProjectileBase.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Components/BoxComponent.h"
#include "Misc/PackageName.h"
#include "Tests/RPGSpearShieldCombatFixture.h"
#include "Tests/RPGSpearShieldTestWorld.h"

namespace RPGSpearShieldTest
{
	struct FCombat : FRPGSpearShieldTestWorld
	{
		ARPGSpearShieldWeapon* Weapon = nullptr;
		ARPGSkillDamageSecurityTestPawn* Enemy = nullptr;

		bool Setup(FAutomationTestBase& Test)
		{
			if (!Initialize(Test)) return false;
			SetStamina(*ASC, 100.f);
			Weapon = Cast<ARPGSpearShieldWeapon>(Equip(Test, TEXT("DA_Item_TrainingSpearShield")));
			Enemy = SpawnEnemy(*Player);
			return Test.TestNotNull(TEXT("Knight equipment"), Weapon) && Test.TestNotNull(TEXT("Enemy"), Enemy);
		}

		FGameplayAbilitySpecHandle Grant(FGameplayTag Input) const
		{
			for (const auto& Spec : ASC->GetActivatableAbilities())
				if (Spec.SourceObject.Get() == Weapon && Spec.GetDynamicSpecSourceTags().HasTagExact(Input)) return Spec.Handle;
			return {};
		}

		bool Active(FGameplayAbilitySpecHandle Handle) const
		{
			auto* Spec = ASC->FindAbilitySpecFromHandle(Handle);
			return Spec && Spec->IsActive();
		}

		void Tap(FGameplayTag Input)
		{
			ASC->OnAbilityInputPressed(Input);
			ASC->OnAbilityInputReleased(Input);
		}

		float Stamina() const { return ASC->GetNumericAttribute(URPGAttributeSet::GetCurrentStaminaAttribute()); }
		int32 Contact() const { return DispatchContact(*Enemy, *Player); }
		float EnemyHP() const { return Enemy->Attributes()->GetCurrentHealth(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearGuardTest, "ProjectRPG.Combat.SpearShield.HeldGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearGuardTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.MustBeHeld.SpearGuard"));
	const auto Handle = F.Grant(Input);
	if (!TestTrue(TEXT("Guard grant on equipped item"), Handle.IsValid())) return false;
	TestEqual(TEXT("Unguarded contact dispatches once"), F.Contact(), 1);
	F.ASC->OnAbilityInputPressed(Input);
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldGuard")))
	{
		TestFalse(TEXT("Missing guard montage grants no protection"), F.Active(Handle));
		TestEqual(TEXT("Missing montage leaves hit intact"), F.Contact(), 1);
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Guard starts on press"), F.Active(Handle))) return false;
	F.Tick(160);
	TestTrue(TEXT("Guard persists past one loop"), F.Active(Handle));
	TestEqual(TEXT("Stance draws spear"), F.Weapon->GetAttachParentSocketName(), FName(TEXT("hand_r")));
	TestEqual(TEXT("Frontal guard suppresses NPC hit"), F.Contact(), 0);
	TestEqual(TEXT("Repeated overlap spends once"), F.Stamina(), 75.f);
	F.Enemy->SetActorLocation(F.Player->GetActorLocation() - F.Player->GetActorForwardVector() * 115.);
	TestEqual(TEXT("Rear attack passes"), F.Contact(), 1);
	F.Enemy->SetActorLocation(F.Player->GetActorLocation() + F.Player->GetActorForwardVector() * 115.);
	F.Enemy->ASC()->AddLooseGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
	TestEqual(TEXT("Unblockable attack passes"), F.Contact(), 1);
	F.Enemy->ASC()->RemoveLooseGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
	TestEqual(TEXT("Unblocked hits cost nothing"), F.Stamina(), 75.f);
	F.ASC->OnAbilityInputReleased(Input);
	F.Tick(20);
	TestFalse(TEXT("Release ends stance"), F.Active(Handle));
	TestEqual(TEXT("Release restores hit event"), F.Contact(), 1);
	if (FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Attack/AM_SpearShieldBasicThrust")))
	{
		F.Tap(RPGGameplayTags::InputTag_LightAttack_GreatSword);
		F.Tick(135);
		TestTrue(TEXT("Thrust after guard hits"), F.EnemyHP() < 1000.f);
		TestEqual(TEXT("Successful thrust restores reserve"), F.Stamina(), 90.f);
	}
	RPGSpearShieldTest::SetStamina(*F.ASC, 25.f);
	F.ASC->OnAbilityInputPressed(Input);
	F.Tick(5);
	TestEqual(TEXT("Last affordable contact blocked"), F.Contact(), 0);
	TestEqual(TEXT("Empty reserve"), F.Stamina(), 0.f);
	TestEqual(TEXT("Exhausted shield allows next hit"), F.Contact(), 1);
	F.ASC->OnAbilityInputReleased(Input);
	F.Tick(70);
	RPGSpearShieldTest::SetStamina(*F.ASC, 100.f);
	F.ASC->OnAbilityInputPressed(Input);
	if (!TestTrue(TEXT("Guard before swap"), F.Active(Handle)) || !F.Equip(*this, TEXT("DA_Item_BowPlaceholder"))) return false;
	F.Tick(20);
	TestNull(TEXT("Swap retires guard"), F.ASC->FindAbilitySpecFromHandle(Handle));
	TestEqual(TEXT("No residual protection after swap"), F.Contact(), 1);
	TestFalse(TEXT("No residual stance tag"), F.ASC->HasMatchingGameplayTag(RPGGameplayTags::Player_Status_Blocking));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearCounterTest, "ProjectRPG.Combat.SpearShield.CounterTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearCounterTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.SpearCounter"));
	const auto Handle = F.Grant(Input);
	if (!TestTrue(TEXT("Counter grant on equipped item"), Handle.IsValid())) return false;
	const FGameplayTag Silence = RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Silence);
	F.ASC->AddLooseGameplayTag(Silence);
	F.Tap(Input);
	TestFalse(TEXT("Silence prevents a new counter cast"), F.Active(Handle));
	F.ASC->RemoveLooseGameplayTag(Silence);
	F.Tap(Input);
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldCounter")))
	{
		TestFalse(TEXT("Missing counter montage fails closed"), F.Active(Handle));
		TestEqual(TEXT("No interception without presentation"), F.Contact(), 1);
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Counter starts on press"), F.Active(Handle))) return false;
	F.Tick(3);
	TestEqual(TEXT("Timed interception suppresses event"), F.Contact(), 0);
	TestEqual(TEXT("Separate hit cannot reuse the same interception"), F.Contact(), 1);
	F.Tick(170);
	const float Boosted = 1000.f - F.EnemyHP();
	TestEqual(TEXT("Timed strike damage"), Boosted, 60.f);
	TestFalse(TEXT("Counter completes"), F.Active(Handle));
	F.Tap(Input);
	TestFalse(TEXT("Counter cooldown"), F.Active(Handle));
	F.Tick(150);
	F.Tap(Input);
	if (!TestTrue(TEXT("Ready after cooldown"), F.Active(Handle))) return false;
	F.Tick(20);
	TestEqual(TEXT("Late hit passes"), F.Contact(), 1);
	F.Tick(150);
	TestEqual(TEXT("No boost for late interception"), 1000.f - F.EnemyHP() - Boosted, 30.f);
	F.Tick(150);
	F.Tap(Input);
	if (!TestTrue(TEXT("Counter before cancellation"), F.Active(Handle))) return false;
	const float Before = F.EnemyHP();
	F.ASC->CancelAbilityHandle(Handle);
	F.Tick(160);
	TestEqual(TEXT("Interrupted counter deals no damage"), F.EnemyHP(), Before);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearAdvanceTest, "ProjectRPG.Combat.SpearShield.AdvanceThrust",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearAdvanceTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.SpearAdvance"));
	const auto Handle = F.Grant(Input);
	if (!TestTrue(TEXT("Advance grant"), Handle.IsValid())) return false;
	auto* Floor = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Floor->AddInstanceComponent(Box);
	Box->SetBoxExtent(FVector(2000, 2000, 50));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -50));
	// CharacterMovement converts root motion through the equipped mesh's
	// component transform. Native ARPGPlayer defaults do not include Manny's yaw.
	const auto* PlayerBP = LoadClass<ARPGPlayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
	if (!TestNotNull(TEXT("Playable player defaults"), PlayerBP)) return false;
	auto* Mesh = F.Player->GetMesh();
	const double NativeYaw = Mesh->GetRelativeRotation().Yaw;
	Mesh->SetRelativeTransform(PlayerBP->GetDefaultObject<ARPGPlayer>()->GetMesh()->GetRelativeTransform());
	auto* Move = F.Player->GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true;
	Move->SetMovementMode(MOVE_Falling);
	F.Tap(Input);
	TestFalse(TEXT("Advance cannot start while falling"), F.Active(Handle));
	F.Tick(90);
	if (!TestTrue(TEXT("Knight landed"), Move->IsMovingOnGround())) return false;
	const FVector Start = F.Player->GetActorLocation();
	F.Enemy->SetActorLocation(Start + FVector(265., 0., 0.));
	F.Tap(Input);
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldAdvance")))
	{
		TestFalse(TEXT("Missing advance montage"), F.Active(Handle));
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Grounded advance starts"), F.Active(Handle))) return false;
	for (int32 Frame = 0; Frame < 200 && F.EnemyHP() == 1000.f; ++Frame) F.Tick(1);
	const FVector AtContact = F.Player->GetActorLocation() - Start;
	F.Tick(150);
	const FVector Travel = F.Player->GetActorLocation() - Start;
	UE_LOG(LogTemp, Display, TEXT("Spear advance nativeYaw=%.2f playerYaw=%.2f contact=%s final=%s hp=%.1f"),
		NativeYaw, Mesh->GetRelativeRotation().Yaw, *AtContact.ToString(), *Travel.ToString(), F.EnemyHP());
	TestTrue(TEXT("Root motion carries the knight forward"), Travel.X > 150. && Travel.X < 340. && FMath::Abs(Travel.Y) < 25.);
	TestEqual(TEXT("Contact after advancing"), F.EnemyHP(), 960.f);
	TestFalse(TEXT("Advance completes"), F.Active(Handle));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearFlurryTest, "ProjectRPG.Combat.SpearShield.PiercingFlurry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearFlurryTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.SpearFlurry"));
	const auto Handle = F.Grant(Input);
	auto* Second = RPGSpearShieldTest::SpawnEnemy(*F.Player, 172.);
	auto* Behind = RPGSpearShieldTest::SpawnEnemy(*F.Player, -115.);
	if (!TestTrue(TEXT("Flurry grant"), Handle.IsValid()) || !Second || !Behind) return false;
	F.Tap(Input);
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldFlurry")))
	{
		TestFalse(TEXT("Missing flurry montage"), F.Active(Handle));
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Flurry starts"), F.Active(Handle))) return false;
	for (int32 i = 0; i < 180 && F.EnemyHP() == 1000.f; ++i) F.Tick(1);
	TestEqual(TEXT("First strike hits first enemy"), F.EnemyHP(), 980.f);
	TestEqual(TEXT("First strike pierces to second"), Second->Attributes()->GetCurrentHealth(), 980.f);
	F.Tick(190);
	TestEqual(TEXT("Second strike hits first enemy"), F.EnemyHP(), 960.f);
	TestEqual(TEXT("Second strike pierces to second"), Second->Attributes()->GetCurrentHealth(), 960.f);
	TestEqual(TEXT("Neither strike reaches behind"), Behind->Attributes()->GetCurrentHealth(), 1000.f);
	TestFalse(TEXT("Flurry completes"), F.Active(Handle));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearBarrierTest, "ProjectRPG.Combat.SpearShield.PartyBarrier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearBarrierTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.SpearBarrier"));
	const auto Handle = F.Grant(Input);
	if (!TestTrue(TEXT("Barrier grant"), Handle.IsValid())) return false;
	auto* Friend = RPGSpearShieldTest::SpawnEnemy(*F.Player, -120.);
	if (!Friend) return false;
	CastChecked<AAIController>(Friend->GetController())->SetGenericTeamId(FGenericTeamId(0));
	auto StrikeAlly = [&]() { return RPGSpearShieldTest::DispatchContact(*F.Enemy, *Friend); };
	TestEqual(TEXT("Exposed ally before barrier"), StrikeAlly(), 1);
	F.Tap(Input);
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldBarrier")))
	{
		TestFalse(TEXT("Missing barrier montage"), F.Active(Handle));
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Barrier starts"), F.Active(Handle))) return false;
	F.Tick(12);
	TestEqual(TEXT("Knight protected from front"), F.Contact(), 0);
	TestEqual(TEXT("Close ally protected behind caster"), StrikeAlly(), 0);
	const FVector Origin = F.Player->GetActorLocation();
	Friend->SetActorLocation(Origin + FVector(-120., 250., 0.));
	TestEqual(TEXT("Ally outside width"), StrikeAlly(), 1);
	Friend->SetActorLocation(Origin + FVector(-350., 0., 0.));
	TestEqual(TEXT("Ally outside range"), StrikeAlly(), 1);
	Friend->SetActorLocation(Origin + FVector(-120., 0., 0.));
	F.Enemy->SetActorLocation(Origin + FVector(-250., 0., 0.));
	TestEqual(TEXT("Rear attack passes barrier"), StrikeAlly(), 1);
	F.Enemy->SetActorLocation(Origin + FVector(115., 0., 0.));
	F.Tick(180);
	TestFalse(TEXT("Barrier expires"), F.Active(Handle));
	TestEqual(TEXT("Ally exposed after expiry"), StrikeAlly(), 1);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearProjectileTest, "ProjectRPG.Combat.SpearShield.ProjectileGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearProjectileTest::RunTest(const FString&)
{
	RPGSpearShieldTest::FCombat F;
	if (!F.Setup(*this)) return false;
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Combat/AM_SpearShieldGuard")))
	{
		AddInfo(TEXT("HeldGuard covers missing-art rejection"));
		return true;
	}
	const FVector Center = F.Player->GetActorLocation();
	F.Enemy->SetActorLocation(Center + FVector(0., 500., 0.));
	F.Player->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);

	// Keep the shooter stationary. Incoming direction is determined by flight,
	// including the case where it differs from the shooter's current position.
	const FTransform At(Center + FVector(750., 0., 0.));
	auto* NPC = F.World->SpawnActorDeferred<ARPGNonPlayerCharacter>(ARPGNonPlayerCharacter::StaticClass(), At);
	if (!NPC) return false;
	NPC->AutoPossessAI = EAutoPossessAI::Disabled;
	NPC->FinishSpawning(At);
	NPC->GetCharacterMovement()->DisableMovement();
	auto* Team = F.World->SpawnActor<AAIController>();
	auto* Field = FindFProperty<FObjectProperty>(APawn::StaticClass(), TEXT("Controller"));
	if (!Team || !Field) return false;
	Team->SetGenericTeamId(FGenericTeamId(1));
	Field->SetObjectPropertyValue_InContainer(NPC, Team);
	Team->SetPawn(NPC);
	auto* ASC = NPC->GetRPGAbilitySystemComponent();
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);

	const auto Input = FGameplayTag::RequestGameplayTag(TEXT("InputTag.MustBeHeld.SpearGuard"));
	F.ASC->OnAbilityInputPressed(Input);
	if (!TestTrue(TEXT("Shield ready"), F.Active(F.Grant(Input)))) return false;
	auto Launch = [&](double Side, bool bWarning)
	{
		auto* Flight = ARPGProjectileBase::LaunchPooledProjectile(ARPGProjectileBase::StaticClass(),
			Center + FVector(Side * 350., 0., 0.), FRotator(0., Side > 0 ? 180. : 0., 0.), NPC, {});
		if (!TestNotNull(TEXT("Live projectile"), Flight)) return false;
		const auto* Telegraph = Flight->FindComponentByClass<URPGJustGuardTelegraphComponent>();
		if (!TestNotNull(TEXT("Projectile warning"), Telegraph)) return false;
		F.Tick(10);
		TestEqual(TEXT("Warning eligibility in flight"), Telegraph->IsGuardableImpact(), bWarning);
		F.Tick(30);
		return TestTrue(TEXT("Flight stops on contact"), IsValid(Flight) && Flight->IsHidden() && !Flight->GetActorEnableCollision());
	};
	if (!Launch(1., true)) return false;
	TestEqual(TEXT("Frontal guarded flight spends once"), F.Stamina(), 75.f);
	if (!Launch(-1., true)) return false;
	TestEqual(TEXT("Rear flight does not trigger guard"), F.Stamina(), 75.f);
	ASC->AddLooseGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
	if (!Launch(1., false)) return false;
	TestEqual(TEXT("Unblockable flight does not trigger guard"), F.Stamina(), 75.f);
	F.ASC->OnAbilityInputReleased(Input);
	return !HasAnyErrors();
}

#endif
