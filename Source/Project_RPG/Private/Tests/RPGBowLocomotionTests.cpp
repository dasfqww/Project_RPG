#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Ability/RPGComboSkillAbility.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "AnimNotify/RPGAnimNotify_Footstep.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Item/Definition/RPGItemDefinition.h"
#include "Item/Definition/RPGItemDefinitionFragments.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowLocomotionTest,
	"ProjectRPG.Animation.BowNormalProfileAndFamilyLink",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowLocomotionTest::RunTest(const FString& Parameters)
{
	const TCHAR* LocalPackage = TEXT("/Game/LocalRPGAnimations/Bow/BS_BowNormalPack");
	auto* Fallback = LoadObject<UBlendSpace1D>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed"));
	const bool bLocal = FPackageName::DoesPackageExist(LocalPackage);
	auto* Local = bLocal ? LoadObject<UBlendSpace1D>(nullptr,
		TEXT("/Game/LocalRPGAnimations/Bow/BS_BowNormalPack.BS_BowNormalPack")) : nullptr;
	if (!TestNotNull(TEXT("Neutral public fallback"), Fallback) ||
		(bLocal && !TestNotNull(TEXT("Installed Bow profile"), Local))) return false;
	UBlendSpace* Expected = Local ? Local : Fallback;
	UClass* MainClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	UClass* BowClass = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Bow.AnimLayer_Bow_C"));
	UClass* BowRoot = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_Bow.MasterAnimLayer_Bow_C"));
	UClass* GreatSwordClass = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_GreatSword.AnimLayer_GreatSword_C"));
	UClass* WeaponClass = LoadClass<ARPGPlayerWeapon>(nullptr,
		TEXT("/Game/Blueprints/Weapon/BP_PlayerWeapon.BP_PlayerWeapon_C"));
	UClass* BowWeaponClass = LoadClass<ARPGPlayerWeapon>(nullptr,
		TEXT("/Game/Blueprints/Weapon/BP_PlayerBow.BP_PlayerBow_C"));
	const auto* Definition = LoadObject<URPGItemDefinition>(nullptr,
		TEXT("/Game/Blueprints/GameData/Item/Weapons/DA_Item_BowPlaceholder.DA_Item_BowPlaceholder"));
	auto* SkeletalMesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	if (!TestNotNull(TEXT("Shared ABP"), MainClass) || !TestNotNull(TEXT("Bow concrete layer"), BowClass)
		|| !TestNotNull(TEXT("Bow family root"), BowRoot) || !TestNotNull(TEXT("GreatSword layer"), GreatSwordClass)
		|| !TestNotNull(TEXT("Existing sword weapon"), WeaponClass) || !TestNotNull(TEXT("Authored Bow weapon"), BowWeaponClass)
		|| !TestNotNull(TEXT("Development item definition"), Definition) || !TestNotNull(TEXT("Player mesh"), SkeletalMesh)) return false;
	const auto* Equipment = Definition->FindFragmentByClass<URPGItemEquipmentDefinitionFragment>();
	if (!TestNotNull(TEXT("Bow equipment fragment"), Equipment)) return false;
	TestEqual(TEXT("Definition resolves actual Bow actor"), Equipment->EquippedActorClass.LoadSynchronous(), BowWeaponClass);
	TestEqual(TEXT("Definition identifies Bow"), Equipment->WeaponType, ERPGGladiatorWeaponType::Bow);
	TestEqual(TEXT("Definition identifies two-handed weapon category"), Equipment->WeaponHandType, EWeaponHandType::TwoHand);
	TestEqual(TEXT("Bow child inherits independent root"), BowClass->GetSuperClass(), BowRoot);
	TestEqual(TEXT("Bow root inherits native layer"), BowRoot->GetSuperClass(), URPGPlayerLinkedAnimLayer::StaticClass());
	TestFalse(TEXT("Bow does not inherit GreatSword"), BowClass->IsChildOf(GreatSwordClass));

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Physical world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Floor = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Floor->AddInstanceComponent(Box);
	Box->SetBoxExtent(FVector(2000, 2000, 50));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -50));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ARPGPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("RPG player"), Player)) return false;
	auto* ASC = Player->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	auto* Movement = Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	auto* Mesh = Player->GetMesh();
	Mesh->SetSkeletalMesh(SkeletalMesh);
	Mesh->SetAnimInstanceClass(MainClass);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Movement->SetMovementMode(MOVE_Falling);
	uint64 Frame = GFrameCounter;
	auto Tick = [&](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> Guard(GFrameCounter, Frame);
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
	};
	Tick(120);
	if (!TestTrue(TEXT("Physical floor contact"), Movement->IsMovingOnGround())) return false;

	// Use the saved Bow actor, not a sword instance with an overwritten layer.
	// The presentation snapshot is still a fixture; no persistent item grant.
	Params.Owner = Player;
	Params.Instigator = Player;
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(BowWeaponClass, FVector(0, 0, 300), FRotator::ZeroRotator, Params);
	auto* Sword = World->SpawnActor<ARPGPlayerWeapon>(WeaponClass, FVector(0, 0, 300), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Bow actor instance"), Weapon) || !TestNotNull(TEXT("Sword actor instance"), Sword)) return false;
	TestEqual(TEXT("Bow owns its authored layer"), Weapon->PlayerWeaponData.WeaponAnimLayerToLink.Get(), BowClass);
	TestEqual(TEXT("Existing sword remains its own family"), Sword->PlayerWeaponData.WeaponAnimLayerToLink.Get(), GreatSwordClass);
	TestEqual(TEXT("Bow actor identity"), Weapon->GetWeaponType(), ERPGGladiatorWeaponType::Bow);
	TestTrue(TEXT("Placeholder has no weapon abilities"), Weapon->PlayerWeaponData.DefaultWeaponAbilities.IsEmpty()
		&& Weapon->PlayerWeaponData.SpecialWeaponAbilities.IsEmpty());
	TestTrue(TEXT("Actual saved cosmetic mesh assigned"), Weapon->GetWeaponMesh()->GetStaticMesh() != nullptr);
	TestEqual(TEXT("Cosmetic root collision disabled"), Weapon->GetWeaponMesh()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Cosmetic hit box disabled"), Weapon->GetWeaponCollisionBox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("Bow never uses the sword stow montage"), Weapon->bUseLegacyStowMontage);
	auto* Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	if (!TestNotNull(TEXT("Real weapon loadout"), Loadout)) return false;
	Loadout->RefreshLoadout(); // bind ASC lifecycle before injecting presentation fixture.
	auto* PresentationProperty = FindFProperty<FStructProperty>(Loadout->GetClass(), TEXT("Presentation"));
	if (!TestNotNull(TEXT("Weapon presentation field"), PresentationProperty)) return false;
	auto* Presentation = PresentationProperty->ContainerPtrToValuePtr<FRPGPlayerWeaponPresentation>(Loadout);
	Presentation->ActiveWeapon = Weapon;
	Presentation->CarryState = ERPGWeaponCarryState::Stowed;
	Loadout->RefreshPresentation();
	TestEqual(TEXT("Bow initially stowed on back"), Weapon->GetAttachParentSocketName(), FName(TEXT("WeaponBackSocket")));
	Loadout->NotifyAttackStarted(GetDefault<URPGComboSkillAbility>()); // presentation event only, no actual attack.
	Tick(30);
	TestEqual(TEXT("Bow follows the left hand"), Weapon->GetAttachParentSocketName(), FName(TEXT("hand_l")));
	auto* Linked = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(BowClass));
	if (!TestNotNull(TEXT("Actual linked Bow instance"), Linked)) return false;
	auto* Main = Cast<URPGPlayerAnimInstance>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("Actual shared main instance"), Main)) return false;
	TestEqual(TEXT("Same shared player instance"), Linked->GetPlayerAnimInstance(), Main);
	TestEqual(TEXT("Bow selects own installed or neutral fallback"), Linked->GetArmedNormalLocomotion(Fallback), Expected);
	auto FindPlayer = [&]() -> FAnimNode_BlendSpacePlayerBase*
	{
		const auto* Interface = IAnimClassInterface::GetFromClass(Linked->GetClass());
		if (!Interface) return nullptr;
		for (FStructProperty* Property : Interface->GetAnimNodeProperties())
		{
			if (Property && Property->Struct->IsChildOf(FAnimNode_BlendSpacePlayerBase::StaticStruct()))
			{
				auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendSpacePlayerBase>(Linked);
				if (Node && Node->GetBlendSpace() == Expected) return Node;
			}
		}
		return nullptr;
	};
	auto AssertPlays = [&]()
	{
		auto* Node = FindPlayer();
		if (!TestNotNull(TEXT("Evaluated Bow gait node"), Node)) return;
		const float Before = Node->GetAccumulatedTime();
		Tick(5);
		TestTrue(TEXT("Bow graph evaluation advances"), !FMath::IsNearlyEqual(Node->GetAccumulatedTime(), Before, .001f));
	};
	AssertPlays();
	const FGameplayTag RageTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.Rage.Active"));
	const FGameplayTag LockTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock"));
	ASC->AddLooseGameplayTag(RageTag);
	ASC->AddLooseGameplayTag(LockTag);
	Tick(30);
	AssertPlays(); // No GreatSword/rage directional dependency; Bow directional aim is later work.
	ASC->RemoveLooseGameplayTag(RageTag);
	ASC->RemoveLooseGameplayTag(LockTag);
	auto* Armed = FindFProperty<FBoolProperty>(MainClass, TEXT("bUseArmedLocomotion"));
	if (!TestNotNull(TEXT("Common carry-state selector"), Armed)) return false;
	TestTrue(TEXT("Drawn selects armed pose"), Armed->GetPropertyValue_InContainer(Main));
	// Exercise the same authoritative timer without invoking an attack or a montage.
	for (const float Delta : { 0.f, 10.1f })
	{
		TGuardValue<uint64> Guard(GFrameCounter, ++Frame);
		World->GetTimerManager().Tick(Delta);
	}
	Tick(30);
	TestEqual(TEXT("Bow uses direct idle stow, not sword sheathing"), Presentation->CarryState, ERPGWeaponCarryState::Stowed);
	TestEqual(TEXT("Bow returns to back socket"), Weapon->GetAttachParentSocketName(), FName(TEXT("WeaponBackSocket")));
	TestFalse(TEXT("Stowed selects unarmed pose"), Armed->GetPropertyValue_InContainer(Main));
	Presentation->ActiveWeapon = Sword;
	Presentation->CarryState = ERPGWeaponCarryState::Drawn;
	Loadout->RefreshPresentation();
	Tick(30);
	TestNull(TEXT("Bow layer unlinked when family changes"), Mesh->GetLinkedAnimLayerInstanceByClass(BowClass));
	TestNotNull(TEXT("Existing GreatSword layer relinked"), Mesh->GetLinkedAnimLayerInstanceByClass(GreatSwordClass));
	TestEqual(TEXT("Sword still uses the original right-hand socket"), Sword->GetAttachParentSocketName(), FName(TEXT("WeaponHandSocket")));
	TestEqual(TEXT("No mutation to existing weapon class defaults"), GetDefault<ARPGPlayerWeapon>(WeaponClass)->PlayerWeaponData.WeaponAnimLayerToLink.Get(), GreatSwordClass);

	if (Local)
	{
		const auto& Samples = Local->GetBlendSamples();
		TestEqual(TEXT("Four distinct Bow samples"), Samples.Num(), 4);
		auto WeightAt = [&](double Speed, FName Name)
		{
			TArray<FBlendSampleData> Weights;
			int32 Cache = INDEX_NONE;
			if (!Local->GetSamplesFromBlendInput(FVector(Speed,0,0), Weights, Cache, false)) return 0.f;
			float Total = 0.f;
			for (const auto& W : Weights)
				if (Samples.IsValidIndex(W.SampleDataIndex) && Samples[W.SampleDataIndex].Animation->GetFName() == Name)
					Total += W.GetClampedWeight();
			return Total;
		};
		for (const auto& Sample : Samples)
		{
			TestTrue(TEXT("Exact serialized sample weight"), FMath::IsNearlyEqual(WeightAt(Sample.SampleValue.X, Sample.Animation->GetFName()), 1.f, .01f));
			TestFalse(TEXT("No root motion in movement clips"), Sample.Animation->HasRootMotion());
			TestTrue(TEXT("Root lock enabled"), Sample.Animation->bForceRootLock);
			int32 Footsteps = 0;
			for (const auto& Notify : Sample.Animation->Notifies)
				if (Cast<URPGAnimNotify_Footstep>(Notify.Notify)) ++Footsteps;
			TestEqual(TEXT("Moving samples have two surface foot contacts"), Footsteps, FMath::IsNearlyZero(Sample.SampleValue.X) ? 0 : 2);
		}
		TestTrue(TEXT("480 cm/s half run"), FMath::IsNearlyEqual(WeightAt(480, TEXT("A_BowRun")), .5f, .01f));
		TestTrue(TEXT("480 cm/s half sprint"), FMath::IsNearlyEqual(WeightAt(480, TEXT("A_BowSprint")), .5f, .01f));
	}
	return true;
}

#endif
