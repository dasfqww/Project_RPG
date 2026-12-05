#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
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
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGGreatSwordLocomotionTest,
	"ProjectRPG.Animation.GreatSwordNormalProfileAndLinkedGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGGreatSwordLocomotionTest::RunTest(const FString&)
{
	static const TCHAR* Base = TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/");
	auto LoadBlend = [&](const TCHAR* Name)
	{
		return LoadObject<UBlendSpace>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Base, Name, Name));
	};
	auto* Fallback = LoadBlend(TEXT("BS_DefaultLocomotion"));
	auto* Directional = LoadBlend(TEXT("BS_DirectionalLocomotion_GreatSword"));
	auto* Rage = LoadBlend(TEXT("BS_RageLocomotion"));
	const TCHAR* LocalPackage = TEXT("/Game/LocalRPGAnimations/GreatSword/BS_GreatSwordNormalPack");
	const bool bLocal = FPackageName::DoesPackageExist(LocalPackage);
	auto* Local = bLocal ? LoadObject<UBlendSpace>(nullptr, *FString(LocalPackage).Append(TEXT(".BS_GreatSwordNormalPack"))) : nullptr;
	if (!TestNotNull(TEXT("Original normal fallback"), Fallback)
		|| !TestNotNull(TEXT("Existing directional asset"), Directional)
		|| !TestNotNull(TEXT("Existing rage asset"), Rage)) return false;
	if (bLocal && !TestNotNull(TEXT("Installed local profile"), Local)) return false;
	auto* Expected = bLocal ? Local : Fallback;
	TestFalse(TEXT("Invalid/incomplete candidates never activate"),
		URPGPlayerLinkedAnimLayer::IsValidArmedNormalProfile(NewObject<UBlendSpace1D>()));

	UClass* MainClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	UClass* LayerClass = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_GreatSword.AnimLayer_GreatSword_C"));
	UClass* WeaponClass = LoadClass<ARPGPlayerWeapon>(nullptr,
		TEXT("/Game/Blueprints/Weapon/BP_PlayerWeapon.BP_PlayerWeapon_C"));
	auto* SkeletalMesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	if (!TestNotNull(TEXT("Compiled main BP"), MainClass) || !TestNotNull(TEXT("GreatSword linked layer"), LayerClass)
		|| !TestNotNull(TEXT("Actual GreatSword weapon class"), WeaponClass) || !TestNotNull(TEXT("Player mesh"), SkeletalMesh)) return false;

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("Physical linked animation world"), World)) return false;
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
	if (!TestNotNull(TEXT("Actual RPG player"), Player)) return false;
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

	// Replicated presentation fixture, using the existing real weapon and link
	// function. No inventory grant or new movement authority is introduced.
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(WeaponClass, FVector(0, 0, 300), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("GreatSword BP weapon"), Weapon)) return false;
	TestEqual(TEXT("Weapon still links same existing layer"), Weapon->PlayerWeaponData.WeaponAnimLayerToLink.Get(), LayerClass);
	auto* Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	auto* PresentationProperty = FindFProperty<FStructProperty>(Loadout->GetClass(), TEXT("Presentation"));
	if (!TestNotNull(TEXT("Replicated public presentation field"), PresentationProperty)) return false;
	auto* Presentation = PresentationProperty->ContainerPtrToValuePtr<FRPGPlayerWeaponPresentation>(Loadout);
	Presentation->ActiveWeapon = Weapon;
	Presentation->CarryState = ERPGWeaponCarryState::Drawn;
	Loadout->RefreshPresentation();
	Tick(30);
	auto* Linked = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(LayerClass));
	if (!TestNotNull(TEXT("Actual linked GreatSword animation instance"), Linked)) return false;
	auto* Main = Cast<URPGPlayerAnimInstance>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("Actual main instance"), Main)) return false;
	TestEqual(TEXT("Same initialized parent instance"), Linked->GetPlayerAnimInstance(), Main);
	TestEqual(TEXT("Normal gait chooses local or clean-checkout baseline"), Linked->GetArmedNormalLocomotion(Fallback), Expected);
	TestEqual(TEXT("Incompatible directional fallback cannot be replaced"), Linked->GetArmedNormalLocomotion(Directional), Directional);
	TestEqual(TEXT("Drawn weapon stays attached to existing hand socket"), Weapon->GetRootComponent()->GetAttachSocketName(), FName(TEXT("WeaponHandSocket")));

	auto FindPlayer = [&](const UBlendSpace* Asset) -> FAnimNode_BlendSpacePlayerBase*
	{
		const auto* Interface = IAnimClassInterface::GetFromClass(Linked->GetClass());
		if (!Interface) return nullptr;
		for (FStructProperty* Property : Interface->GetAnimNodeProperties())
		{
			if (Property && Property->Struct->IsChildOf(FAnimNode_BlendSpacePlayerBase::StaticStruct()))
			{
				auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendSpacePlayerBase>(Linked);
				if (Node && Node->GetBlendSpace() == Asset) return Node;
			}
		}
		return nullptr;
	};
	auto AssertPlays = [&](UBlendSpace* Asset, const TCHAR* Label)
	{
		auto* Node = FindPlayer(Asset);
		if (!TestNotNull(Label, Node)) return;
		const float Before = Node->GetAccumulatedTime();
		Tick(5);
		TestTrue(FString::Printf(TEXT("%s evaluation advances"), Label),
			!FMath::IsNearlyEqual(Node->GetAccumulatedTime(), Before, .001f));
	};
	AssertPlays(Expected, TEXT("Evaluated ordinary drawn gait node"));
	// Both special branches must remain the previously authored assets and
	// target lock must still take priority over rage.
	const FGameplayTag LockTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock"));
	const FGameplayTag RageTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.Rage.Active"));
	ASC->AddLooseGameplayTag(RageTag);
	Tick(30);
	AssertPlays(Rage, TEXT("Unchanged rage gait node"));
	ASC->AddLooseGameplayTag(LockTag);
	Tick(30);
	AssertPlays(Directional, TEXT("Unchanged target-lock gait during rage"));
	ASC->RemoveLooseGameplayTag(LockTag);
	ASC->RemoveLooseGameplayTag(RageTag);
	Tick(30);
	AssertPlays(Expected, TEXT("Normal gait resumes after special branches"));
	auto* Armed = FindFProperty<FBoolProperty>(MainClass, TEXT("bUseArmedLocomotion"));
	if (!TestNotNull(TEXT("Existing carry-state graph selector"), Armed)) return false;
	TestTrue(TEXT("Drawn state still chooses armed branch"), Armed->GetPropertyValue_InContainer(Main));
	Presentation->CarryState = ERPGWeaponCarryState::Stowed;
	Loadout->RefreshPresentation();
	Tick(30);
	TestFalse(TEXT("Stowed weapon returns to existing unarmed branch"), Armed->GetPropertyValue_InContainer(Main));
	TestEqual(TEXT("Stowed weapon still uses original back socket"), Weapon->GetRootComponent()->GetAttachSocketName(), FName(TEXT("WeaponBackSocket")));

	if (bLocal)
	{
		TestTrue(TEXT("Complete local profile accepted"), URPGPlayerLinkedAnimLayer::IsValidArmedNormalProfile(Local));
		const auto& Samples = Local->GetBlendSamples();
		TArray<FBlendSampleData> Weights;
		auto WeightAt = [&](double Speed, FName SequenceName)
		{
			Weights.Reset();
			int32 Cache = INDEX_NONE;
			if (!Local->GetSamplesFromBlendInput(FVector(Speed,0,0), Weights, Cache, false)) return 0.f;
			float Total = 0.f;
			for (const auto& W : Weights)
			{
				if (Samples.IsValidIndex(W.SampleDataIndex) && Samples[W.SampleDataIndex].Animation->GetFName() == SequenceName)
					Total += W.GetClampedWeight();
			}
			return Total;
		};
		for (const auto& S : Samples)
		{
			TestTrue(TEXT("Each authored gait has exact serialized weight"), FMath::IsNearlyEqual(WeightAt(S.SampleValue.X, S.Animation->GetFName()), 1.f, .01f));
			int32 Footsteps = 0;
			for (const auto& Notify : S.Animation->Notifies)
				if (Cast<URPGAnimNotify_Footstep>(Notify.Notify)) ++Footsteps;
			TestEqual(TEXT("Only locomoting gait clips emit two existing surface foot contacts"),
				Footsteps, FMath::IsNearlyZero(S.SampleValue.X) ? 0 : 2);
		}
		TestTrue(TEXT("480 cm/s is half run"), FMath::IsNearlyEqual(WeightAt(480, TEXT("A_GreatSwordRun")), .5f, .01f));
		TestTrue(TEXT("480 cm/s is half sprint"), FMath::IsNearlyEqual(WeightAt(480, TEXT("A_GreatSwordSprint")), .5f, .01f));
	}
	// Lifecycle and family isolation: a missing/unconfigured path cannot load on
	// the animation worker and does not substitute another family's gait.
	auto* Fixture = NewObject<URPGPlayerLinkedAnimLayer>(Mesh, LayerClass);
	Fixture->OptionalArmedNormalLocomotionPath = TEXT("/Game/LocalRPGAnimations/Missing/Profile.Profile");
	Fixture->NativeInitializeAnimation();
	TestEqual(TEXT("Missing optional package preserves fallback"), Fixture->GetArmedNormalLocomotion(Fallback), Fallback);
	Fixture->NativeUninitializeAnimation();
	TestNull(TEXT("Uninitializing clears cached asset"), Fixture->ResolvedArmedNormalLocomotion.Get());
	Fixture->OptionalArmedNormalLocomotionPath.Empty();
	Fixture->NativeInitializeAnimation();
	TestEqual(TEXT("Unconfigured layer has no optional pose"), Fixture->GetArmedNormalLocomotion(Fallback), Fallback);
	Fixture->NativeUninitializeAnimation();
	return true;
}

#endif