#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "Components/BoxComponent.h"
#include "Misc/PackageName.h"
#include "Tests/RPGSpearShieldTestWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGKnightActions, "ProjectRPG.Animation.SpearShieldActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGKnightActions::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* Weapon = F.Equip(*this, TEXT("DA_Item_TrainingSpearShield"));
	if (!Weapon) return false;
	auto* Mesh = F.Player->GetMesh();
	auto* Layer = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(Weapon->PlayerWeaponData.WeaponAnimLayerToLink));
	if (!TestNotNull(TEXT("Knight layer"), Layer)) return false;
	auto* Floor = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Box);
	Floor->AddInstanceComponent(Box);
	Box->SetBoxExtent(FVector(2000, 2000, 50));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -50));
	auto* Movement = F.Player->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Falling);
	F.Tick(90);
	if (!TestTrue(TEXT("Player on ground"), Movement->IsMovingOnGround())) return false;
	auto* Fallback = LoadObject<UBlendSpace>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed"));
	if (!TestNotNull(TEXT("Public gait"), Fallback)) return false;
	const auto Lock = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock"));
	F.ASC->AddLooseGameplayTag(Lock);
	F.Tick(18);
	const bool Directional = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Directional/BS_SpearShieldDirectionalPack"));
	TestEqual(TEXT("Lock uses directional grid only when installed"), Layer->ShouldUseArmedDirectionalLocomotion(Fallback), Directional);
	TestEqual(TEXT("Missing grid preserves fallback"), Layer->GetArmedDirectionalLocomotion(Fallback) != Fallback, Directional);
	F.ASC->RemoveLooseGameplayTag(Lock);
	F.Tick(18);
	TestFalse(TEXT("Unlock returns to normal gait"), Layer->ShouldUseArmedDirectionalLocomotion(Fallback));
	auto* Profile = Weapon->GetActionProfile();
	F.Loadout->RequestWeaponDraw();
	if (!FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/SpearShield/Actions/DA_SpearShieldActions")))
	{
		TestNull(TEXT("Optional actions absent"), Profile);
		TestEqual(TEXT("Missing draw remains stowed"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Stowed);
		return !HasAnyErrors();
	}
	if (!TestNotNull(TEXT("Installed actions"), Profile) || !TestEqual(TEXT("Jump phases"), Profile->JumpClips.Num(), 6)) return false;
	TestTrue(TEXT("Knight draw starts"), Profile->Draw && Mesh->GetAnimInstance()->Montage_IsPlaying(Profile->Draw));
	F.Tick(80);
	TestEqual(TEXT("Knight draw finishes"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Drawn);
	TestTrue(TEXT("Optional roll supplied"), Profile->Roll && Profile->Roll->GetName() == TEXT("AM_SpearShieldRoll"));
	auto* Clip = FindFProperty<FObjectPropertyBase>(Layer->GetClass(), TEXT("WeaponJumpAnimation"));
	auto* Active = FindFProperty<FBoolProperty>(Layer->GetClass(), TEXT("bUseWeaponJumpPose"));
	if (!Clip || !Active) return false;
	F.Player->LaunchCharacter(FVector(0, 0, 360), true, true);
	F.Tick(2);
	TestTrue(TEXT("Knight takeoff"), Clip->GetObjectPropertyValue_InContainer(Layer) == Profile->JumpClips[0]);
	F.Tick(20);
	TestTrue(TEXT("Knight airborne loop"), Clip->GetObjectPropertyValue_InContainer(Layer) == Profile->JumpClips[2]);
	F.Tick(80);
	TestFalse(TEXT("Landing returns to gait"), Active->GetPropertyValue_InContainer(Layer));
	return !HasAnyErrors();
}
#endif
