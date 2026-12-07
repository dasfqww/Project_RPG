#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGBowBasicShotAbility.h"
#include "Ability/Player/RPGGameplayAbility_WeaponStance.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "InputMappingContext.h"
#include "Item/RPGBowArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RPGGameplayTags.h"
#include "Tests/RPGSkillDamageSecurityTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowBasicShotTest, "ProjectRPG.Combat.Bow.BasicShotLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowBasicShotTest::RunTest(const FString&)
{
	auto* BowClass = LoadClass<ARPGPlayerWeapon>(nullptr,
		TEXT("/Game/Blueprints/Weapon/BP_PlayerBow.BP_PlayerBow_C"));
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	auto* AnimClass = LoadClass<UAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	if (!TestNotNull(TEXT("Bow weapon"), BowClass) || !TestNotNull(TEXT("Manny"), Mesh)
		|| !TestNotNull(TEXT("Unchanged shared ABP"), AnimClass)) return false;
	const auto* Bow = BowClass->GetDefaultObject<ARPGPlayerWeapon>();
	const auto& Grants = Bow->PlayerWeaponData.DefaultWeaponAbilities;
	if (!TestEqual(TEXT("Exactly one Bow attack"), Grants.Num(), 1)) return false;
	TestEqual(TEXT("Independent native Bow ability"), Grants[0].AbilityToGrant.Get(), URPGBowBasicShotAbility::StaticClass());
	TestEqual(TEXT("Existing light action route"), Grants[0].InputTag, RPGGameplayTags::InputTag_LightAttack_GreatSword.GetTag());
	const auto* Context = Bow->PlayerWeaponData.WeaponInputMappingContext.Get();
	if (!TestNotNull(TEXT("Independent Bow input context"), Context)) return false;
	TestTrue(TEXT("At least one light attack binding"), !Context->GetMappings().IsEmpty());
	for (const auto& Mapping : Context->GetMappings())
		TestEqual(TEXT("Only the existing generic light action"), GetNameSafe(Mapping.Action), FString(TEXT("IA_LightAttack_Weapon")));

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num,
		&Init);
	if (!TestNotNull(TEXT("Physics world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ARPGPlayer>(FVector(0,0,200), FRotator::ZeroRotator, Params);
	auto* Controller = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Team controller"), Controller)) return false;
	Controller->SetGenericTeamId(FGenericTeamId(0));
	// The native Player has no authored startup data; supply only the normal level
	// source and an owner-local equipment read-model fixture, never a persistent grant.
	auto* ControllerProperty = FindFProperty<FObjectProperty>(APawn::StaticClass(), TEXT("Controller"));
	if (!TestNotNull(TEXT("Fixture controller field"), ControllerProperty)) return false;
	ControllerProperty->SetObjectPropertyValue_InContainer(Player, Controller);
	Controller->SetPawn(Player);
	Player->GetMesh()->SetSkeletalMesh(Mesh);
	Player->GetMesh()->SetAnimInstanceClass(AnimClass);
	Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Player->GetCharacterMovement()->DisableMovement();
	auto* ASC = Player->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackSpeedAttribute(), 1.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 1.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCriticalChanceAttribute(), 0.f);

	FGameplayAbilitySpec LevelSource(URPGGameplayAbility_WeaponStance::StaticClass(), 1);
	LevelSource.SourceObject = Player;
	LevelSource.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_EquipWeapon);
	ASC->GiveAbility(LevelSource);
	Params.Owner = Player;
	Params.Instigator = Player;
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(BowClass, Player->GetActorLocation(), FRotator::ZeroRotator, Params);
	auto* Equipment = Player->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	auto* Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	if (!TestNotNull(TEXT("Equipment"), Equipment) || !TestNotNull(TEXT("Loadout"), Loadout)
		|| !TestNotNull(TEXT("Actual Bow actor"), Weapon)) return false;
	auto* SnapshotsProperty = FindFProperty<FArrayProperty>(Equipment->GetClass(), TEXT("EquipmentSnapshots"));
	if (!TestNotNull(TEXT("Equipment snapshot fixture"), SnapshotsProperty)) return false;
	auto* Snapshots = SnapshotsProperty->ContainerPtrToValuePtr<TArray<FRPGEquipmentSnapshot>>(Equipment);
	FRPGEquipmentSnapshot Snapshot;
	Snapshot.ItemId = FGuid::NewGuid();
	Snapshot.DefinitionId = FPrimaryAssetId(TEXT("RPGItemDefinition"), TEXT("BowFixture"));
	Snapshot.DefinitionVersion = 1;
	Snapshot.SlotType = EEquipmentSlotType::Weapon_Primary_R;
	Snapshot.WeaponType = ERPGGladiatorWeaponType::Bow;
	Snapshot.WeaponHandType = EWeaponHandType::TwoHand;
	Snapshot.EquippedActor = Weapon;
	Snapshots->Add(Snapshot);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	Loadout->RefreshLoadout();
	FGameplayAbilitySpecHandle AttackHandle;
	for (const auto& Spec : ASC->GetActivatableAbilities())
		if (Spec.Ability && Spec.Ability->IsA<URPGBowBasicShotAbility>() && Spec.SourceObject.Get() == Weapon)
			AttackHandle = Spec.Handle;
	if (!TestTrue(TEXT("Real loadout grants Bow spec with actual source"), AttackHandle.IsValid())) return false;
	TestEqual(TEXT("Initial bow stowed"), Weapon->GetAttachParentSocketName(), FName(TEXT("WeaponBackSocket")));
	const FGameplayTag AttackInput = RPGGameplayTags::InputTag_LightAttack_GreatSword;
	auto Press = [&]() { ASC->OnAbilityInputPressed(AttackInput); ASC->OnAbilityInputReleased(AttackInput); };
	auto Active = [&]() { const auto* Spec = ASC->FindAbilitySpecFromHandle(AttackHandle); return Spec && Spec->IsActive(); };
	uint64 Frame = GFrameCounter;
	auto Tick = [&](int32 Count)
	{
		for (int32 I=0; I<Count; ++I)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> Guard(GFrameCounter, Frame);
			World->Tick(LEVELTICK_All, 1.f/60.f);
		}
	};
	auto CountArrows = [&]()
	{
		int32 Count = 0;
		for (TActorIterator<ARPGBowArrowProjectile> It(World); It; ++It)
			if (IsValid(*It)) ++Count;
		return Count;
	};
	if (!URPGBowBasicShotAbility::ResolveLocalMontage())
	{
		Press();
		TestFalse(TEXT("Absent licensed montage fails closed"), Active());
		TestEqual(TEXT("No projectile without local art"), CountArrows(), 0);
		return true;
	}
	Params.Owner = nullptr;
	Params.Instigator = nullptr;
	auto* Target = World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(FVector(1050,0,200), FRotator::ZeroRotator, Params);
	auto* EnemyController = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Damage target"), Target) || !TestNotNull(TEXT("Enemy team"), EnemyController)) return false;
	EnemyController->SetGenericTeamId(FGenericTeamId(1));
	EnemyController->Possess(Target);
	auto* TargetCollision = Cast<UCapsuleComponent>(Target->GetRootComponent());
	TargetCollision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	const float OriginalHP = Target->Attributes()->GetCurrentHealth();

	Press();
	if (!TestTrue(TEXT("Real GAS input starts basic shot"), Active())) return false;
	Tick(25);
	TestEqual(TEXT("Wind-up creates no projectile"), CountArrows(), 0);
	TestEqual(TEXT("Attack draws on left hand"), Weapon->GetAttachParentSocketName(), FName(TEXT("hand_l")));
	ASC->CancelAbilityHandle(AttackHandle);
	Tick(135);
	TestEqual(TEXT("Cancelled shot creates no projectile"), CountArrows(), 0);
	TestEqual(TEXT("Cancelled shot does no damage"), Target->Attributes()->GetCurrentHealth(), OriginalHP);
	Press();
	if (!TestTrue(TEXT("Second shot starts"), Active())) return false;
	Tick(80);
	TestEqual(TEXT("Release notify produces exactly one visible projectile"), CountArrows(), 1);
	Press();
	Tick(50);
	TestEqual(TEXT("Projectile consumed at impact"), CountArrows(), 0);
	TestTrue(TEXT("Server confirmed impact changes HP once"), Target->Attributes()->GetCurrentHealth() < OriginalHP);
	const float AfterHitHP = Target->Attributes()->GetCurrentHealth();
	Tick(90);
	TestEqual(TEXT("Repeated press during active shot did not duplicate impact"), Target->Attributes()->GetCurrentHealth(), AfterHitHP);
	TestFalse(TEXT("Montage completion ends GAS ability"), Active());

	// Block the game-space flight with a wall: no damage gets through.
	auto* Wall = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Wall->AddInstanceComponent(Box);
	Box->InitBoxExtent(FVector(20,150,150));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(500,0,200));
	Press();
	Tick(170);
	TestEqual(TEXT("World obstacle consumes projectile"), CountArrows(), 0);
	TestEqual(TEXT("World obstacle protects target"), Target->Attributes()->GetCurrentHealth(), AfterHitHP);
	Wall->Destroy();

	// Friendly collision consumes the traveling effect without HP damage.
	EnemyController->SetGenericTeamId(FGenericTeamId(0));
	Press();
	Tick(170);
	TestEqual(TEXT("Friendly target no damage"), Target->Attributes()->GetCurrentHealth(), AfterHitHP);
	EnemyController->SetGenericTeamId(FGenericTeamId(1));

	Press();
	Tick(25);
	Equipment->SetActiveEquipState(EEquipState::None);
	TestNull(TEXT("Removing active weapon revokes attack grant"), ASC->FindAbilitySpecFromHandle(AttackHandle));
	Tick(170);
	TestEqual(TEXT("Weapon removal suppresses pending release"), CountArrows(), 0);
	TestEqual(TEXT("Weapon removal prevents damage"), Target->Attributes()->GetCurrentHealth(), AfterHitHP);
	return true;
}

#endif
