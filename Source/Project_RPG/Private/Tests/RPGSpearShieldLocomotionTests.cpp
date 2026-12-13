#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSpearShieldLocomotionTest,
	"ProjectRPG.Animation.SpearShieldNormalProfileAndFamilyLink",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSpearShieldLocomotionTest::RunTest(const FString&)
{
	const TCHAR* Package = TEXT("/Game/LocalRPGAnimations/SpearShield/BS_SpearShieldNormalPack");
	const FString AssetPath = FString(Package) + TEXT(".BS_SpearShieldNormalPack");
	const bool bPackInstalled = FPackageName::DoesPackageExist(Package);
	auto* Pack = bPackInstalled ? LoadObject<UBlendSpace1D>(nullptr, *AssetPath) : nullptr;
	auto* Fallback = LoadObject<UBlendSpace1D>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed"));
	auto* MeshAsset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	auto* MainClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	auto* Family = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_SpearShield.MasterAnimLayer_SpearShield_C"));
	auto* Concrete = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_SpearShield.AnimLayer_SpearShield_C"));
	if (!TestNotNull(TEXT("Public fallback"), Fallback) || !TestNotNull(TEXT("Manny mesh"), MeshAsset)
		|| !TestNotNull(TEXT("Common player ABP"), MainClass) || !TestNotNull(TEXT("Knight family"), Family)
		|| !TestNotNull(TEXT("Knight concrete layer"), Concrete)
		|| (bPackInstalled && !TestNotNull(TEXT("Installed optional profile loads"), Pack))) return false;
	TestEqual(TEXT("Concrete layer inherits the knight family"), Concrete->GetSuperClass(), Family);
	TestEqual(TEXT("Family uses the shared native implementation"), Family->GetSuperClass(), URPGPlayerLinkedAnimLayer::StaticClass());
	auto* Path = FindFProperty<FStrProperty>(Concrete, TEXT("OptionalArmedNormalLocomotionPath"));
	if (!TestNotNull(TEXT("Soft profile setting"), Path)) return false;
	TestEqual(TEXT("Only a soft path is required for the local profile"),
		Path->GetPropertyValue_InContainer(Concrete->GetDefaultObject()), AssetPath);

	if (Pack)
	{
		TestEqual(TEXT("Pack and player use the same skeleton"), Pack->GetSkeleton(), MeshAsset->GetSkeleton());
		const auto& Samples = Pack->GetBlendSamples();
		if (!TestEqual(TEXT("Idle, walk, run and sprint samples"), Samples.Num(), 4)) return false;
		const FName Names[] = {TEXT("A_SpearShieldIdle"), TEXT("A_SpearShieldWalk"), TEXT("A_SpearShieldRun"), TEXT("A_SpearShieldSprint")};
		const float Speeds[] = {0.f, 127.32f, 400.f, 560.f};
		const float Rates[] = {1.f, 1.f, 400.f / 259.88f, 560.f / 492.77f};
		for (int32 Gait = 0; Gait < UE_ARRAY_COUNT(Names); ++Gait)
		{
			const FBlendSample* Sample = Samples.FindByPredicate([&](const FBlendSample& Entry)
			{
				return Entry.Animation && Entry.Animation->GetFName() == Names[Gait];
			});
			if (!TestNotNull(*Names[Gait].ToString(), Sample)) return false;
			const float Speed = Sample->SampleValue.X;
			TestTrue(TEXT("Gait matches its measured player speed"), FMath::IsNearlyEqual(Speed, Speeds[Gait], .05f));
			TestFalse(TEXT("Gait animation is in-place"), Sample->Animation->bEnableRootMotion);
			TestTrue(TEXT("Playback rate matches the source root speed"), FMath::IsNearlyEqual(Sample->RateScale, Rates[Gait], .002f));
			TArray<FBlendSampleData> Weights;
			int32 GridIndex = INDEX_NONE;
			Pack->GetSamplesFromBlendInput(FVector(Speed, 0, 0), Weights, GridIndex, false);
			const bool bFullWeight = Weights.ContainsByPredicate([&](const FBlendSampleData& Weight)
			{
				return Samples.IsValidIndex(Weight.SampleDataIndex) && &Samples[Weight.SampleDataIndex] == Sample
					&& FMath::IsNearlyEqual(Weight.GetClampedWeight(), 1.f, .01f);
			});
			TestTrue(TEXT("Player speed evaluates its authored gait at full weight"), bFullWeight);
		}
	}

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Animation test world"), World)) return false;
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
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	auto* ASC = Player->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	auto* Movement = Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	auto* Mesh = Player->GetMesh();
	Mesh->SetSkeletalMesh(MeshAsset);
	Mesh->SetAnimInstanceClass(MainClass);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// A transient drawn weapon drives the same presentation path as a future knight item.
	Params.Owner = Player;
	Params.Instigator = Player;
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	auto* Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	if (!TestNotNull(TEXT("Transient weapon"), Weapon) || !TestNotNull(TEXT("Player loadout"), Loadout)) return false;
	Weapon->PlayerWeaponData.WeaponAnimLayerToLink = Concrete;
	auto* Field = FindFProperty<FStructProperty>(Loadout->GetClass(), TEXT("Presentation"));
	if (!TestNotNull(TEXT("Public presentation state"), Field)) return false;
	auto* Presentation = Field->ContainerPtrToValuePtr<FRPGPlayerWeaponPresentation>(Loadout);
	Presentation->ActiveWeapon = Weapon;
	Presentation->CarryState = ERPGWeaponCarryState::Drawn;
	Loadout->RefreshPresentation();
	auto* Linked = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(Concrete));
	auto* Main = Cast<URPGPlayerAnimInstance>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("Evaluated knight layer"), Linked) || !TestNotNull(TEXT("Shared player instance"), Main)) return false;
	TestEqual(TEXT("Layer uses the live common ABP"), Linked->GetPlayerAnimInstance(), Main);
	UBlendSpace* Expected = Pack ? Pack : Fallback;
	TestEqual(TEXT("Layer resolves the installed profile or public fallback"), Linked->GetArmedNormalLocomotion(Fallback), Expected);

	// Exercise the linked gait graph with the real player mesh before equipment authoring.
	uint64 Frame = GFrameCounter;
	auto Tick = [&]()
	{
		Frame = FMath::Max(Frame, GFrameCounter) + 1;
		TGuardValue<uint64> NextFrame(GFrameCounter, Frame);
		World->Tick(LEVELTICK_All, 1.f / 60.f);
	};
	Movement->SetMovementMode(MOVE_Falling);
	for (int32 I = 0; I < 120; ++I) Tick();
	if (!TestTrue(TEXT("Player reaches the floor"), Movement->IsMovingOnGround())) return false;
	const auto* Interface = IAnimClassInterface::GetFromClass(Concrete);
	if (!TestNotNull(TEXT("Compiled layer graph"), Interface)) return false;
	TArray<FAnimNode_BlendSpacePlayerBase*> Players;
	for (FStructProperty* Property : Interface->GetAnimNodeProperties())
	{
		if (!Property || !Property->Struct->IsChildOf(FAnimNode_BlendSpacePlayerBase::StaticStruct())) continue;
		auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendSpacePlayerBase>(Linked);
		if (Node->GetBlendSpace() == Expected) Players.Add(Node);
	}
	// Both graph branches can hold BS_Unarmed when the local pack is absent.
	// Identify the active one by its clock, independent of compiled property order.
	TArray<float> InitialTimes;
	for (auto* PlayerNode : Players) InitialTimes.Add(PlayerNode->GetAccumulatedTime());
	for (int32 I = 0; I < 5; ++I) Tick();
	for (int32 I = Players.Num() - 1; I >= 0; --I)
		if (FMath::IsNearlyEqual(Players[I]->GetAccumulatedTime(), InitialTimes[I], .001f))
			Players.RemoveAt(I);
	if (!TestEqual(TEXT("Knight graph has one active normal gait player"), Players.Num(), 1)) return false;
	const auto* Node = Players[0];
	TestTrue(TEXT("Idle supplies zero gait speed"), FMath::IsNearlyZero(Node->GetPosition().X, .1));
	const float StartTime = Node->GetAccumulatedTime();
	for (int32 I = 0; I < 30; ++I)
	{
		Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
		Tick();
	}
	const double Speed = Movement->Velocity.Size2D();
	TestTrue(TEXT("Ground movement reaches the linked gait speed axis"), Speed > 100.
		&& FMath::IsNearlyEqual(Node->GetPosition().X, Speed, 2.));
	TestTrue(TEXT("Shared graph evaluates the selected gait"), !FMath::IsNearlyEqual(Node->GetAccumulatedTime(), StartTime, .001f));
	AddInfo(Pack ? TEXT("Installed SpearShield profile evaluated") : TEXT("Public fallback evaluated without SpearShield profile"));
	return !HasAnyErrors();
}

#endif
