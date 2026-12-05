#if WITH_DEV_AUTOMATION_TESTS

#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "AnimNotify/RPGAnimNotify_Footstep.h"
#include "Character/RPGPlayer.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/RPGTestWorldCleanup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGUnarmedSprintTest,
	"ProjectRPG.Animation.UnarmedSprintProfileAndWeights",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGUnarmedSprintTest::RunTest(const FString&)
{
	UClass* AnimClass = LoadClass<URPGPlayerAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	if (!TestNotNull(TEXT("Authored player AnimBP class"), AnimClass)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); };
	auto* Player = World->SpawnActor<ARPGPlayer>();
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	auto* Anim = NewObject<URPGPlayerAnimInstance>(Player->GetMesh(), AnimClass);
	Anim->NativeInitializeAnimation();
	auto* Selected = Anim->UnarmedLocomotionBlendSpace.Get();
	auto LoadIfPresent = [](const TCHAR* Package, const TCHAR* Object) -> UBlendSpace*
	{
		return FPackageName::DoesPackageExist(Package) ? LoadObject<UBlendSpace>(nullptr, Object) : nullptr;
	};
	auto* Base = LoadIfPresent(TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack"),
		TEXT("/Game/LocalRPGAnimations/Common/BS_UnarmedPack.BS_UnarmedPack"));
	auto* Sprint = LoadIfPresent(TEXT("/Game/LocalRPGAnimations/Common/Sprint/BS_UnarmedPackSprint"),
		TEXT("/Game/LocalRPGAnimations/Common/Sprint/BS_UnarmedPackSprint.BS_UnarmedPackSprint"));
	TestEqual(TEXT("Missing extension preserves the current profile"), URPGPlayerAnimInstance::SelectUnarmedSprintLocomotion(Base, nullptr), Base);
	TestEqual(TEXT("Missing base cannot use an extension"), URPGPlayerAnimInstance::SelectUnarmedSprintLocomotion(nullptr, Sprint), static_cast<UBlendSpace*>(nullptr));
	if (!Base || !Sprint)
	{
		TestEqual(TEXT("Actual AnimBP safely resolves the installed base or public fallback"), Selected,
			Base ? Base : Anim->DefaultUnarmedLocomotion.Get());
		Anim->NativeUninitializeAnimation();
		AddInfo(TEXT("Sprint extension absent; earlier unarmed profile remains selected."));
		return true;
	}
	if (!TestEqual(TEXT("Actual AnimBP resolves the complete extension"), Selected, Sprint)) return false;
	TestEqual(TEXT("Base profile remains three gaits"), Base->GetBlendSamples().Num(), 3);
	TestEqual(TEXT("Expanded profile adds exactly one gait"), Sprint->GetBlendSamples().Num(), 4);
	TestEqual(TEXT("Extended axis reaches existing 1.4x move speed cap"), Sprint->GetBlendParameter(0).Max, 560.f);
	auto Weights = [&](const UBlendSpace* Profile, float Speed)
	{
		TArray<FBlendSampleData> Data;
		int32 Cache = INDEX_NONE;
		TMap<FName, float> Result;
		TestTrue(TEXT("Engine blend evaluation returns valid samples"), Profile->GetSamplesFromBlendInput(FVector(Speed, 0, 0), Data, Cache, false));
		for (const FBlendSampleData& Sample : Data)
		{
			if (Profile->GetBlendSamples().IsValidIndex(Sample.SampleDataIndex))
			{
				const auto* Clip = Profile->GetBlendSamples()[Sample.SampleDataIndex].Animation.Get();
				if (Clip) Result.FindOrAdd(Clip->GetFName()) += Sample.GetClampedWeight();
			}
		}
		return Result;
	};
	for (const auto& Sample : Base->GetBlendSamples())
	{
		const auto AtSample = Weights(Base, Sample.SampleValue.X);
		TestTrue(FString::Printf(TEXT("Base authored sample %s has full weight"), *Sample.Animation->GetName()),
			FMath::IsNearlyEqual(AtSample.FindRef(Sample.Animation->GetFName()), 1.f, .01f));
	}
	for (float Speed : {0.f, 90.f, 185.52f, 300.f, 400.f})
	{
		const auto Before = Weights(Base, Speed);
		const auto After = Weights(Sprint, Speed);
		for (const auto& Sample : Base->GetBlendSamples())
		{
			const FName Name = Sample.Animation->GetFName();
			TestTrue(TEXT("Existing idle/walk/run blend weights are unchanged"),
				FMath::IsNearlyEqual(Before.FindRef(Name), After.FindRef(Name), .02f));
		}
		TestTrue(TEXT("No sprint weight at ordinary running speed"), FMath::IsNearlyZero(After.FindRef(TEXT("A_CommonSprint")), .01f));
	}
	const auto Mid = Weights(Sprint, 480.f);
	TestTrue(TEXT("Midpoint smoothly blends run and sprint"), FMath::IsNearlyEqual(Mid.FindRef(TEXT("A_CommonRun")), .5f, .03f)
		&& FMath::IsNearlyEqual(Mid.FindRef(TEXT("A_CommonSprint")), .5f, .03f));
	const auto Top = Weights(Sprint, 560.f);
	TestTrue(TEXT("Maximum ordinary move speed uses full sprint"), FMath::IsNearlyEqual(Top.FindRef(TEXT("A_CommonSprint")), 1.f, .01f));
	const auto* Clip = Sprint->GetBlendSamples().FindByPredicate([](const FBlendSample& Sample) { return Sample.SampleValue.X > 400.f; });
	TestTrue(TEXT("Sprint does not move the capsule through animation"), Clip && Clip->Animation && !Clip->Animation->HasRootMotion() && Clip->Animation->bForceRootLock);
	if (Clip && Clip->Animation)
	{
		TSet<FName> Feet;
		int32 ContactCount = 0;
		for (const FAnimNotifyEvent& Event : Clip->Animation->Notifies)
		{
			if (const auto* Foot = Cast<URPGAnimNotify_Footstep>(Event.Notify.Get()))
			{
				++ContactCount;
				Feet.Add(Foot->FootBone);
				TestNotNull(TEXT("Sprint uses shared surface-footstep audio"), Foot->AudioData.Get());
			}
		}
		TestTrue(TEXT("Saved sprint has exactly one contact for each foot"), ContactCount == 2 && Feet.Contains(TEXT("foot_l")) && Feet.Contains(TEXT("foot_r")));
	}
	auto* Movement = Player->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	const float PreviousCap = Movement->GetMaxSpeed();
	Movement->Velocity = FVector(560, 0, 0);
	Anim->NativeUpdateAnimation(.05f);
	Anim->NativeThreadSafeUpdateAnimation(.05f);
	auto* SpeedProperty = FindFProperty<FFloatProperty>(AnimClass, TEXT("GroundSpeed"));
	if (TestNotNull(TEXT("Actual graph speed binding"), SpeedProperty))
	{
		TestEqual(TEXT("Actual animation captures high velocity"), SpeedProperty->GetPropertyValue_InContainer(Anim), 560.f);
	}
	TestEqual(TEXT("Animation resolution never changes movement cap"), Movement->GetMaxSpeed(), PreviousCap);
	TestEqual(TEXT("Animation resolution never changes movement velocity"), Movement->Velocity, FVector(560, 0, 0));
#if WITH_EDITOR
	auto* Incomplete = DuplicateObject<UBlendSpace>(Sprint, GetTransientPackage());
	Incomplete->DeleteSample(0);
	TestEqual(TEXT("Incomplete extension falls back to base"), URPGPlayerAnimInstance::SelectUnarmedSprintLocomotion(Base, Incomplete), Base);
	auto* Changed = DuplicateObject<UBlendSpace>(Sprint, GetTransientPackage());
	const int32 RunIndex = Changed->GetBlendSamples().IndexOfByPredicate([](const FBlendSample& Sample) { return FMath::IsNearlyEqual(Sample.SampleValue.X, 400.f); });
	if (TestTrue(TEXT("Run sample exists"), RunIndex != INDEX_NONE))
	{
		TestTrue(TEXT("Fixture changes original gait speed"), Changed->EditSampleValue(RunIndex, FVector(420, 0, 0)));
		TestEqual(TEXT("Extension altering ordinary gait must be rejected"), URPGPlayerAnimInstance::SelectUnarmedSprintLocomotion(Base, Changed), Base);
	}
#endif
	Anim->NativeUninitializeAnimation();
	TestNull(TEXT("Uninitialization clears the selected optional profile"), Anim->UnarmedLocomotionBlendSpace.Get());
	AddInfo(TEXT("Engine weights at ordinary gait speeds, the run/sprint crossover and speed cap verified; no movement rules changed."));
	return true;
}

#endif
