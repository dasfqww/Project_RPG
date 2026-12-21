#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGElementSpellAbility.h"
#include "Ability/Player/RPGFireBoltAbility.h"
#include "Ability/Skill/RPGElementClassSkillAbility.h"
#include "Ability/Skill/RPGPilgrimClassSkillAbility.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "Combat/RPGSupportBuff.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "UI/Content/RPGDungeonPartyCombatWidget.h"
#include "UI/Vitals/RPGSupportBuffBar.h"
#include "UI/Vitals/RPGPlayerVitalsWidget.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
#include "Component/Combat/RPGShieldComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Component/UI/QuickSlotComponent.h"
#include "Components/BoxComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Misc/App.h"
#include "PlayerClass/Development/RPGPlayerClassDevelopmentProfile.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Skill/RPGSkillDefinition.h"
#include "Tests/RPGSpearShieldCombatFixture.h"
#include "Tests/RPGSpearShieldTestWorld.h"

namespace RPGPilgrimTests
{
	const TCHAR* ProfilePath = TEXT("/Game/LocalRPGAnimations/PilgrimCleric/DA_PilgrimCleric_Development");

	struct FPractice : FRPGSpearShieldTestWorld
	{
		UQuickSlotComponent* Slots = nullptr;
		TArray<FGameplayAbilitySpecHandle> Grants;

		bool Start(FAutomationTestBase& Test, bool bIdentity = true, bool bMutable = false)
		{
			if (!Initialize(Test)) return false;
			auto* Profile = LoadObject<URPGPlayerClassDevelopmentProfile>(nullptr,
				*(FString(ProfilePath) + TEXT(".DA_PilgrimCleric_Development")));
			FRPGPlayerSkillRestoreData Record;
			FText Error;
			if (!Test.TestTrue(TEXT("Valid class and three learned spells"), Profile && Profile->BuildRestoreData(Record, Error)
				&& Profile->ClassDefinition->ClassId == TEXT("PilgrimCleric") && Profile->SkillSlots.Num() == 3)) return false;
			Record.bIdentityUnlocked = bIdentity;
			Record.bConfigurationMutable = bMutable;
			auto* Growth = Player->FindComponentByClass<URPGPlayerSkillComponent>();
			auto* OwnerComponent = Player->FindComponentByClass<URPGPlayerClassComponent>();
			Slots = Player->FindComponentByClass<UQuickSlotComponent>();
			if (!Growth || !OwnerComponent || !Slots) return false;
			const uint32 Generation = Growth->BeginClassSkillRestore(Record.ClassId);
			if (!Test.TestTrue(TEXT("Restore learned spells"), Growth->CompleteClassSkillRestore(
				Generation, Profile->ClassDefinition, Record, Error))) return false;
			OwnerComponent->NotifyAbilitySystemReady(*ASC, 1);
			if (!Equip(Test, TEXT("DA_Item_TrainingStaff"))) return false;
			Test.TestNotNull(TEXT("Staff retains the basic attack"), ASC->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()));
			Test.TestFalse(TEXT("No fusion from a shared staff"), URPGElementFusionAbility::AllowsFusion(*Player, *ASC));
			for (const auto& Spec : ASC->GetActivatableAbilities())
				Test.TestFalse(TEXT("No weapon-only elemental shortcuts"), Spec.Ability->IsA<URPGElementSpellAbility>());
			for (auto Tag : Profile->SkillSlots)
			{
				const auto* Binding = Profile->ClassDefinition->FindSkill(Tag);
				const auto* Grant = Binding ? ASC->FindAbilitySpecFromClass(Binding->AbilityClass.Get()) : nullptr;
				if (!Test.TestTrue(TEXT("Grant belongs to this player"), Grant && Grant->SourceObject.Get() == Player)) return false;
				Grants.Add(Grant->Handle);
			}
			Test.TestFalse(TEXT("Unslotted spells cannot start"), ASC->TryActivateAbility(Grants[0]));
			if (!Test.TestTrue(TEXT("Initialize slots"), Slots->InitializeSkillSlotsFromRecord(Generation, Profile->SkillSlots, Error))) return false;
			Tick(4);
			return true;
		}

		bool Press(int32 Index)
		{
			Slots->BeginUseSkillSlot(Index);
			Slots->EndUseSkillSlot(Index);
			const auto* Spec = ASC->FindAbilitySpecFromHandle(Grants[Index]);
			return Spec && Spec->IsActive();
		}

		ARPGPlayer* AddAlly(FVector Offset, float Health)
		{
			auto* Ally = World->SpawnActor<ARPGPlayer>(Player->GetActorLocation() + Offset, FRotator::ZeroRotator);
			auto* Team = World->SpawnActor<AAIController>();
			if (!Ally || !Team) return nullptr;
			Team->SetGenericTeamId(FGenericTeamId(0));
			FindFProperty<FObjectProperty>(APawn::StaticClass(), TEXT("Controller"))->SetObjectPropertyValue_InContainer(Ally, Team);
			Team->SetPawn(Ally);
			Ally->GetCharacterMovement()->DisableMovement();
			auto* Other = Ally->GetRPGAbilitySystemComponent();
			Other->InitAbilityActorInfo(Ally, Ally);
			Other->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 200.f);
			Other->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), Health);
			return Ally;
		}
	};

	float HP(ARPGPlayer* Player)
	{
		return Player->GetRPGAbilitySystemComponent()->GetNumericAttribute(URPGAttributeSet::GetCurrentHealthAttribute());
	}

	float Shield(ARPGPlayer* Player)
	{
		const auto* Component = Player->FindComponentByClass<URPGShieldComponent>();
		return Component ? Component->GetShieldState().Remaining : 0.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPilgrimParty, "ProjectRPG.Combat.PilgrimCleric.Companionship",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPilgrimParty::RunTest(const FString&)
{
	using namespace RPGPilgrimTests;
	if (!FPackageName::DoesPackageExist(ProfilePath))
	{
		AddInfo(TEXT("Optional staff class assets absent. No dev profile was installed."));
		return true;
	}
	FPractice F;
	if (!F.Start(*this)) return false;
	auto* Near = F.AddAlly(FVector(0, 300, 0), 90.f);
	auto* Far = F.AddAlly(FVector(0, -660, 0), 10.f);
	auto* Down = F.AddAlly(FVector(-180, 0, 0), 0.f);
	auto* First = RPGSpearShieldTest::SpawnEnemy(*F.Player, 230.);
	auto* Second = RPGSpearShieldTest::SpawnEnemy(*F.Player, 410.);
	if (!TestTrue(TEXT("Spawn three allies and two enemies"), Near && Far && Down && First && Second)) return false;
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 60.f);
	auto* Meter = NewObject<URPGCombatContributionComponent>(First);
	First->AddInstanceComponent(Meter);
	Meter->RegisterComponent();
	FRPGCombatContributionReceiverProfile Config;
	Config.bEnabled = true;
	if (!TestTrue(TEXT("Stagger enabled"), Meter->ConfigureForNewAttempt(Config))) return false;

	if (!TestTrue(TEXT("Mercy starts in slot one"), F.Press(0))) return false;
	F.Tick(150);
	TestTrue(TEXT("Mercy strikes only the first enemy"), First->Attributes()->GetCurrentHealth() < 1000.f
		&& Second->Attributes()->GetCurrentHealth() == 1000.f);
	TestEqual(TEXT("Lowest eligible fraction receives 8% even at higher absolute HP"), HP(Near), 106.f);
	TestEqual(TEXT("Companionship returns 4% once"), HP(F.Player), 64.f);
	const auto* Stats = Near->GetRPGAbilitySystemComponent()->GetSet<URPGAttributeSet>();
	TestTrue(TEXT("Mercy speeds attacks"), FMath::IsNearlyEqual(RPGPlayerSpeed::AttackScale(*Stats), 1.06f));
	TestTrue(TEXT("Mercy speeds movement"), FMath::IsNearlyEqual(RPGPlayerSpeed::MovementScale(*Stats), 1.08f));
	TestTrue(TEXT("Caster also receives haste"), F.ASC->GetNumericAttribute(URPGAttributeSet::GetAttackSpeedPercentAttribute()) > 0.f);
	TestEqual(TEXT("No distant healing"), HP(Far), 10.f);
	TestEqual(TEXT("No resurrection"), HP(Down), 0.f);
	TestFalse(TEXT("Mercy cooldown"), F.Press(0));

	const float Before = First->Attributes()->GetCurrentHealth();
	if (!TestTrue(TEXT("Bell starts"), F.Press(1))) return false;
	F.Tick(140);
	TestTrue(TEXT("Bell strikes both enemies"), First->Attributes()->GetCurrentHealth() < Before
		&& Second->Attributes()->GetCurrentHealth() < 1000.f);
	TestEqual(TEXT("Two hits grant just one shield"), Shield(F.Player), 8.f);
	TestEqual(TEXT("Holy shield scales with ally maximum"), Shield(Near), 16.f);
	TestEqual(TEXT("No distant shield"), Shield(Far), 0.f);
	TestEqual(TEXT("No shield for downed allies"), Shield(Down), 0.f);
	TestTrue(TEXT("Two hits grant one defense buff"), FMath::IsNearlyEqual(Stats->GetDefense(), 1.15f));
	TestTrue(TEXT("No distant buffs"), RPGSupportBuff::Read(Far->GetRPGAbilitySystemComponent(), F.World->GetTimeSeconds()).IsEmpty());
	TestTrue(TEXT("No buffs for downed allies"), RPGSupportBuff::Read(Down->GetRPGAbilitySystemComponent(), F.World->GetTimeSeconds()).IsEmpty());
	if (auto* Layer = Near->FindComponentByClass<URPGShieldComponent>())
		TestEqual(TEXT("Absorbs actual damage"), Layer->AbsorbDamage(6.f), 0.f);
	F.Tick(220);
	TestEqual(TEXT("Unspent shield expires"), Shield(Near), 0.f);
	TestTrue(TEXT("Defense survives the shorter shield"), FMath::IsNearlyEqual(Stats->GetDefense(), 1.15f));

	const float BeforeFirst = First->Attributes()->GetCurrentHealth();
	const float BeforeSecond = Second->Attributes()->GetCurrentHealth();
	// Isolate the attack gain from the random critical roll on the next cast.
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCriticalDamageAttribute(), 1.f);
	if (!TestTrue(TEXT("Judgment starts"), F.Press(2))) return false;
	F.Tick(150);
	TestTrue(TEXT("Judgment pierces both enemies"), First->Attributes()->GetCurrentHealth() < BeforeFirst
		&& Second->Attributes()->GetCurrentHealth() < BeforeSecond);
	TestEqual(TEXT("Judgment contributes once"), Meter->GetContributionState().Stagger, 20.f);
	TestEqual(TEXT("Judgment does not heal"), HP(F.Player), 64.f);
	TestEqual(TEXT("Piercing two enemies grants one attack bonus"), Stats->GetAttack(), 1.04f);
	TestEqual(TEXT("One critical chance bonus"), Stats->GetCriticalChance(), .32f);
	const float AfterFirst = First->Attributes()->GetCurrentHealth();
	F.Tick(120);
	if (!TestTrue(TEXT("Judgment recasts inside the buff window"), F.Press(2))) return false;
	F.Tick(150);
	TestTrue(TEXT("Existing valor increases the next approved hit"),
		AfterFirst - First->Attributes()->GetCurrentHealth() > BeforeFirst - AfterFirst);
	TestEqual(TEXT("Second cast grants second stack"), Stats->GetAttack(), 1.08f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPilgrimConditions, "ProjectRPG.Combat.PilgrimCleric.ReleaseAndCover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPilgrimConditions::RunTest(const FString&)
{
	using namespace RPGPilgrimTests;
	if (!FPackageName::DoesPackageExist(ProfilePath))
	{
		AddInfo(TEXT("Optional staff class assets absent. No dev profile was installed."));
		return true;
	}
	FPractice F;
	if (!F.Start(*this, false, true)) return false;
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 97.f);
	if (!TestTrue(TEXT("Empty shot starts"), F.Press(0))) return false;
	F.Tick(150);
	TestTrue(TEXT("No haste on miss"), RPGSupportBuff::Read(F.ASC, F.World->GetTimeSeconds()).IsEmpty());
	F.Tick(300);
	TestEqual(TEXT("Missing cannot heal"), HP(F.Player), 97.f);
	auto* Ally = F.AddAlly(FVector(0, 300, 0), 12.f);
	auto* Enemy = RPGSpearShieldTest::SpawnEnemy(*F.Player, 250.);
	if (!TestTrue(TEXT("Ally and enemy"), Ally && Enemy)) return false;
	auto* Wall = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Wall->AddInstanceComponent(Box);
	Box->InitBoxExtent(FVector(65, 10, 120));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(F.Player->GetActorLocation() + FVector(0, 150, 0));
	if (!TestTrue(TEXT("Fire with a covered ally"), F.Press(0))) return false;
	F.Tick(150);
	TestTrue(TEXT("Cover blocks haste"), RPGSupportBuff::Read(Ally->GetRPGAbilitySystemComponent(), F.World->GetTimeSeconds()).IsEmpty());
	F.Tick(300);
	TestEqual(TEXT("Self rescue clamps at maximum"), HP(F.Player), 100.f);
	TestEqual(TEXT("Cannot heal through cover"), HP(Ally), 12.f);
	Wall->Destroy();
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 70.f);
	if (!TestTrue(TEXT("Cast without passive"), F.Press(0))) return false;
	F.Tick(150);
	TestEqual(TEXT("Ally still healed"), HP(Ally), 28.f);
	TestEqual(TEXT("Locked passive grants no self heal"), HP(F.Player), 70.f);

	const float Before = Enemy->Attributes()->GetCurrentHealth();
	if (!TestTrue(TEXT("Begin bell"), F.Press(1))) return false;
	F.ASC->CancelAbilityHandle(F.Grants[1]);
	F.Tick(140);
	TestEqual(TEXT("Cancelled release cannot damage"), Enemy->Attributes()->GetCurrentHealth(), Before);
	TestEqual(TEXT("No cancelled shield"), Shield(F.Player), 0.f);
	TestTrue(TEXT("No cancelled defense bonus"), FMath::IsNearlyEqual(Ally->GetRPGAbilitySystemComponent()->GetSet<URPGAttributeSet>()->GetDefense(), 1.f));
	F.Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	TestFalse(TEXT("No spell without staff"), F.Press(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSupportBuffLifetime, "ProjectRPG.Combat.SupportBuff.Lifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSupportBuffLifetime::RunTest(const FString&)
{
	using namespace RPGSupportBuff;
	RPGPilgrimTests::FPractice F;
	if (!F.Initialize(*this)) return false;
	auto* Other = F.AddAlly(FVector(0, 300, 0), 150.f);
	if (!TestNotNull(TEXT("Second caster"), Other)) return false;
	auto* Control = F.Player->GetCombatControlComponent();
	const auto* Stats = F.ASC->GetSet<URPGAttributeSet>();
	const auto Clock = [&]() { return F.World->GetTimeSeconds(); };
	if (!TestTrue(TEXT("First grant"), Grant(*F.Player, *F.Player, ERPGSupportBuff::Valor))) return false;
	F.Tick(90);
	TestTrue(TEXT("Second caster shares stack"), Grant(*Other, *F.Player, ERPGSupportBuff::Valor));
	F.Tick(90);
	TestTrue(TEXT("At cap refresh"), Grant(*Other, *F.Player, ERPGSupportBuff::Valor));
	const auto State = Read(F.ASC, Clock());
	if (!TestTrue(TEXT("One refreshed two-stack effect"), State.Num() == 1 && State[0].Stacks == 2
		&& State[0].EndsAt > Clock() + 5.9)) return false;
	TestEqual(TEXT("Two stacks raise attack by eight percent"), Stats->GetAttack(), 1.08f);
	TestEqual(TEXT("Two stacks add four critical points"), Stats->GetCriticalChance(), .04f);
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 2.f);
	TestEqual(TEXT("New base while active"), Stats->GetAttack(), 2.16f);
	Grant(*Other, *F.Player, ERPGSupportBuff::Haste);
	Grant(*Other, *F.Player, ERPGSupportBuff::Protection);
	auto* Movement = F.Player->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	const float HastedSpeed = Movement->GetMaxSpeed();
	Control->CleanseDebuffs();
	TestEqual(TEXT("Debuff cleanse leaves all buffs"), Read(F.ASC, Clock()).Num(), 3);
	Remove(F.ASC, ERPGSupportBuff::Haste);
	TestTrue(TEXT("Walking speed uses haste while active"), HastedSpeed > 0.f
		&& FMath::IsNearlyEqual(HastedSpeed, Movement->GetMaxSpeed() * 1.08f, .01f));
	Movement->DisableMovement();
	TestTrue(TEXT("Selective removal"), Read(F.ASC, Clock()).Num() == 2 && Stats->GetMoveSpeedPercent() == 0.f);
	F.Tick(240);
	TestEqual(TEXT("Outlives initial timer"), Stats->GetAttack(), 2.16f);
	F.Tick(130);
	TestTrue(TEXT("Expiry respects new base and other effects"), Stats->GetAttack() == 2.f
		&& Stats->GetCriticalChance() == 0.f && Read(F.ASC, Clock()).Num() == 1);
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 0.f);
	TestTrue(TEXT("Death clears buffs"), Read(F.ASC, Clock()).IsEmpty() && Stats->GetDefense() == 1.f);
	TestFalse(TEXT("No posthumous grant"), Grant(*Other, *F.Player, ERPGSupportBuff::Haste));
	F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	TestTrue(TEXT("New life"), Grant(*Other, *F.Player, ERPGSupportBuff::Haste));
	Control->ResetForAvatarReuse();
	TestTrue(TEXT("Avatar reset clears buffs"), Read(F.ASC, Clock()).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSupportBuffHUD, "ProjectRPG.Combat.SupportBuff.OwnerAndParty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSupportBuffHUD::RunTest(const FString&)
{
	RPGPilgrimTests::FPractice F;
	if (!F.Initialize(*this)) return false;
	auto* VitalsClass = LoadClass<URPGPlayerVitalsWidget>(nullptr,
		TEXT("/Game/Blueprints/UI/PlayerHUD/Modules/WBP_PlayerVitals.WBP_PlayerVitals_C"));
	auto* PartyClass = LoadClass<URPGDungeonPartyCombatWidget>(nullptr,
		TEXT("/Game/Blueprints/UI/Party/WBP_DungeonPartyCombat_LeftCenter.WBP_DungeonPartyCombat_LeftCenter_C"));
	if (!TestTrue(TEXT("Authored status hosts"), VitalsClass && PartyClass)) return false;
	auto* Owner = CreateWidget<URPGPlayerVitalsWidget>(F.World, VitalsClass);
	auto* Party = CreateWidget<URPGDungeonPartyCombatWidget>(F.World, PartyClass);
	if (!TestTrue(TEXT("Both HUDs"), Owner && Party)) return false;
	const auto OwnerSlate = Owner->TakeWidget();
	const auto PartySlate = Party->TakeWidget();
	auto* Local = Cast<URPGSupportBuffBar>(Owner->GetWidgetFromName(TEXT("PlayerBuffs")));
	auto* Remote = Cast<URPGSupportBuffBar>(Party->GetWidgetFromName(TEXT("PartyBuffIcons0")));
	if (!TestTrue(TEXT("Buff strips alongside original HUD"), Local && Remote && Owner->GetWidgetFromName(TEXT("PlayerDebuffs")))) return false;
	Owner->SetVitalsSource(F.ASC);
	RPGSupportBuff::Grant(*F.Player, *F.Player, ERPGSupportBuff::Haste);
	RPGSupportBuff::Grant(*F.Player, *F.Player, ERPGSupportBuff::Valor);
	F.Tick(10);
	const double Now = F.World->GetTimeSeconds();
	FRPGDungeonPartyCombatSnapshot Snapshot;
	auto& Member = Snapshot.Members.AddDefaulted_GetRef();
	Member.Presence = ERPGDungeonPartyPresence::ServerObserved;
	FRPGDungeonPartyCombatPresentation::SetVitals(Member, true, 100.f, 100.f, false);
	FRPGDungeonPartyCombatPresentation::CaptureDebuffs(Member, F.ASC, F.Player->GetCombatControlComponent(), Now);
	Party->SetPartySnapshot(Snapshot, Now);
	TestTrue(TEXT("Both strips use same server effects"), Local->GetDisplayed().Num() == 2
		&& Remote->GetDisplayed() == Local->GetDisplayed() && !FRPGDungeonPartyCombatPresentation::NeedsCleanse(Member, Now));
	const auto Before = Member;
	FRPGDungeonPartyCombatPresentation::CaptureDebuffs(Member, F.ASC, F.Player->GetCombatControlComponent(), Now + .1);
	TestTrue(TEXT("Stable capture"), Member == Before);
	Party->SetPartySnapshot(Snapshot, Now + 5.2);
	TestTrue(TEXT("First icon expires without a server delta"), Remote->GetDisplayed().Num() == 1
		&& Remote->GetDisplayed()[0].Kind == ERPGSupportBuff::Valor);
	Member.Presence = ERPGDungeonPartyPresence::ReconnectGrace;
	Party->SetPartySnapshot(Snapshot, Now);
	TestTrue(TEXT("No stale peer buffs"), Remote->GetDisplayed().IsEmpty());
	Owner->SetVitalsSource(nullptr);
	TestTrue(TEXT("Local unbind"), Local->GetDisplayed().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGPilgrimFeedback, "ProjectRPG.Combat.PilgrimCleric.ConfirmedFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGPilgrimFeedback::RunTest(const FString&)
{
	using namespace RPGPilgrimTests;
	if (!FApp::CanEverRender() || !FPackageName::DoesPackageExist(ProfilePath))
	{
		AddInfo(TEXT("Rendered feedback needs a rendering client and the local staff class."));
		return true;
	}
	FPractice F;
	if (!F.Start(*this)) return false;
	// The isolated world ticks synchronously. Hold the two soft assets for the duration of the test.
	TStrongObjectPtr<UMaterial> Light(LoadObject<UMaterial>(nullptr, TEXT("/Game/Effects/SkillSignals/M_PilgrimLight.M_PilgrimLight")));
	TStrongObjectPtr<UStaticMesh> Plane(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	auto* Partner = F.AddAlly(FVector(0, 300, 0), 200.f);
	if (!TestTrue(TEXT("Feedback fixtures ready"), Light.IsValid() && Plane.IsValid() && Partner)) return false;
	const auto Marks = [&](ARPGPlayer* Player, bool bAttached)
	{
		int32 Count = 0;
		for (auto* Part : TInlineComponentArray<UMaterialBillboardComponent*>(Player))
		{
			if (!Part->IsRegistered() || !Part->GetMaterial(0) || Part->GetMaterial(0)->GetMaterial() != Light.Get()) continue;
			TestTrue(TEXT("Presentation never intercepts a hit"), Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
			if ((Part->GetAttachParent() == Player->GetRootComponent()) == bAttached) ++Count;
		}
		return Count;
	};

	if (!TestTrue(TEXT("Cast at empty space"), F.Press(0))) return false;
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		F.Tick(1);
		if (Marks(F.Player, false) || Marks(F.Player, true) || Marks(Partner, true))
			return TestTrue(TEXT("A miss cannot show contact or healing"), false);
	}
	F.Tick(330);
	auto* Enemy = RPGSpearShieldTest::SpawnEnemy(*F.Player, 300.);
	if (!Enemy) return false;
	for (bool bWounded : { false, true })
	{
		if (bWounded)
		{
			F.ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 70.f);
			Partner->GetRPGAbilitySystemComponent()->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 50.f);
		}
		const float Before = Enemy->Attributes()->GetCurrentHealth();
		if (!TestTrue(TEXT("Mercy starts"), F.Press(0))) return false;
		for (int32 Frame = 0; Frame < 120 && Enemy->Attributes()->GetCurrentHealth() == Before; ++Frame) F.Tick(1);
		TestEqual(TEXT("One contact even at full health"), Marks(F.Player, false), 1);
		TestEqual(TEXT("Healing follows only a healed partner"), Marks(Partner, true), bWounded ? 1 : 0);
		TestEqual(TEXT("Companionship follows only a healed caster"), Marks(F.Player, true), bWounded ? 1 : 0);
		F.Tick(450);
		TestEqual(TEXT("Transient marks expire"), Marks(F.Player, false) + Marks(F.Player, true) + Marks(Partner, true), 0);
	}
	return true;
}

#endif
