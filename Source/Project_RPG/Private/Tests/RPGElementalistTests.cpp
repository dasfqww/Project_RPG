#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGFireBoltAbility.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "InputMappingContext.h"
#include "Item/RPGFireBoltProjectile.h"
#include "Misc/PackageName.h"
#include "RPGSharedTags.h"
#include "Tests/RPGElementalistFixture.h"
#include "Tests/RPGSpearShieldTestWorld.h"
#include "UObject/ObjectKey.h"

namespace RPGElementalistTest
{
	static AActor* AddBlock(UWorld& World, FVector Location, FVector Extent)
	{
		auto* Actor = World.SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Actor->AddInstanceComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Actor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGElementalistStaffTest, "ProjectRPG.Combat.Elementalist.StaffAndLocomotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGElementalistStaffTest::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* Staff = F.Equip(*this, TEXT("DA_Item_TrainingStaff"));
	if (!TestNotNull(TEXT("Staff actor"), Staff)) return false;
	FRPGEquipmentSnapshot Snapshot;
	TestTrue(TEXT("Staff occupies the two-handed weapon slot"), F.Equipment->FindWeaponSnapshot(EWeaponHandType::TwoHand, Snapshot)
		&& Snapshot.WeaponType == ERPGGladiatorWeaponType::Staff && Snapshot.WeaponHandType == EWeaponHandType::TwoHand);
	TestTrue(TEXT("Staff has a public training mesh"), Staff->GetWeaponMesh() && Staff->GetWeaponMesh()->GetStaticMesh()
		&& Staff->GetWeaponMesh()->GetStaticMesh()->GetFName() == TEXT("SM_TrainingStaff"));
	auto* Mesh = F.Player->GetMesh();
	auto* Layer = LoadClass<URPGPlayerLinkedAnimLayer>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Elementalist.AnimLayer_Elementalist_C"));
	if (!TestNotNull(TEXT("Elementalist linked layer"), Layer)) return false;
	auto* Linked = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(Layer));
	if (!TestNotNull(TEXT("Reconciled staff activates its own layer"), Linked)) return false;
	TestEqual(TEXT("Initially stowed"), Staff->GetAttachParentSocketName(), Staff->StowedPresentationSocket);
	F.Loadout->NotifyAttackStarted(GetDefault<URPGFireBoltAbility>());
	TestEqual(TEXT("Drawn in the right hand"), Staff->GetAttachParentSocketName(), FName(TEXT("hand_r")));
	auto* Fallback = LoadObject<UBlendSpace1D>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed"));
	const TCHAR* Package = TEXT("/Game/LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack");
	const bool bInstalled = FPackageName::DoesPackageExist(Package);
	auto* Profile = bInstalled ? LoadObject<UBlendSpace1D>(nullptr, *(FString(Package) + TEXT(".BS_ElementalistNormalPack"))) : Fallback;
	if (!TestNotNull(TEXT("Expected locomotion profile"), Profile) || !TestNotNull(TEXT("Public fallback"), Fallback)) return false;
	TestEqual(TEXT("Linked layer selects installed or fallback profile"), Linked->GetArmedNormalLocomotion(Fallback), static_cast<UBlendSpace*>(Profile));
	if (bInstalled) TestEqual(TEXT("Idle, walk, run and sprint"), Profile->GetBlendSamples().Num(), 4);

	RPGElementalistTest::AddBlock(*F.World, FVector(0, 0, -50), FVector(2000, 2000, 50));
	auto* Movement = F.Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->SetMovementMode(MOVE_Falling);
	F.Tick(90);
	if (!TestTrue(TEXT("Player grounded"), Movement->IsMovingOnGround())) return false;
	auto* Interface = IAnimClassInterface::GetFromClass(Layer);
	if (!TestNotNull(TEXT("Compiled locomotion graph"), Interface)) return false;
	TMap<FAnimNode_BlendSpacePlayerBase*, float> Players;
	for (FStructProperty* Property : Interface->GetAnimNodeProperties())
	{
		if (!Property || !Property->Struct->IsChildOf(FAnimNode_BlendSpacePlayerBase::StaticStruct())) continue;
		auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendSpacePlayerBase>(Linked);
		if (Node->GetBlendSpace() == Profile) Players.Add(Node, Node->GetAccumulatedTime());
	}
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		F.Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
		F.Tick(1);
	}
	const double Speed = Movement->Velocity.Size2D();
	int32 Playing = 0;
	for (const auto& Pair : Players)
		if (!FMath::IsNearlyEqual(Pair.Key->GetAccumulatedTime(), Pair.Value, .001f)
			&& FMath::IsNearlyEqual(Pair.Key->GetPosition().X, Speed, 2.)) ++Playing;
	TestTrue(TEXT("Ground movement drives exactly one active gait player"), Speed > 100. && Playing == 1);
	F.Tick(720);
	TestEqual(TEXT("Idle timer stows staff"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Stowed);
	TestEqual(TEXT("Staff returns to its stowed socket"), Staff->GetAttachParentSocketName(), Staff->StowedPresentationSocket);
	for (const TCHAR* Name : { TEXT("DA_Item_TrainingSpearShield"), TEXT("DA_Item_BowPlaceholder"), TEXT("DA_Item_GreatSword") })
	{
		auto* Replacement = F.Equip(*this, Name);
		if (!TestNotNull(Name, Replacement)) return false;
		TestNull(TEXT("Replacement retires the staff layer"), Mesh->GetLinkedAnimLayerInstanceByClass(Layer));
		TestNull(TEXT("Replacement cannot retain Fire Bolt"), F.ASC->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()));
		TestNotNull(TEXT("Replacement installs its own linked layer"), Mesh->GetLinkedAnimLayerInstanceByClass(Replacement->PlayerWeaponData.WeaponAnimLayerToLink));
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGElementalistActionsTest, "ProjectRPG.Combat.Elementalist.DirectionalAndActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGElementalistActionsTest::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* Staff = F.Equip(*this, TEXT("DA_Item_TrainingStaff"));
	if (!Staff) return false;
	auto* Mesh = F.Player->GetMesh();
	auto* Layer = Cast<URPGPlayerLinkedAnimLayer>(Mesh->GetLinkedAnimLayerInstanceByClass(Staff->PlayerWeaponData.WeaponAnimLayerToLink));
	auto* Fallback = LoadObject<UBlendSpace>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed"));
	if (!TestNotNull(TEXT("Staff layer"), Layer) || !TestNotNull(TEXT("Public gait"), Fallback)) return false;
	RPGElementalistTest::AddBlock(*F.World, FVector(0, 0, -50), FVector(2000, 2000, 50));
	auto* Move = F.Player->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	F.Tick(90);
	if (!TestTrue(TEXT("Player landed"), Move->IsMovingOnGround())) return false;
	const auto Lock = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock"));
	F.ASC->AddLooseGameplayTag(Lock);
	// The real lock-on ability requests a draw after choosing its target.
	// A tag alone leaves the common graph on the unarmed branch.
	auto* Profile = Staff->GetActionProfile();
	F.Loadout->RequestWeaponDraw();
	const bool bActions = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Elementalist/Actions/DA_ElementalistActions"));
	if (bActions)
	{
		if (!TestNotNull(TEXT("Staff actions"), Profile) || !TestEqual(TEXT("Jump phases"), Profile->JumpClips.Num(), 6)) return false;
		TestTrue(TEXT("Staff draw starts"), Profile->Draw && Mesh->GetAnimInstance()->Montage_IsPlaying(Profile->Draw));
		F.Tick(90);
		TestEqual(TEXT("Staff draw completes"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Drawn);
	}
	else
	{
		TestNull(TEXT("Optional actions absent"), Profile);
		TestEqual(TEXT("No draw montage, no draw request"), F.Loadout->GetCarryState(), ERPGWeaponCarryState::Stowed);
		F.Loadout->NotifyAttackStarted(GetDefault<URPGFireBoltAbility>());
	}
	F.Tick(24);
	const bool bInstalled = FPackageName::DoesPackageExist(TEXT("/Game/LocalRPGAnimations/Elementalist/Directional/BS_ElementalistDirectionalPack"));
	auto* Grid = Layer->GetArmedDirectionalLocomotion(Fallback);
	TestEqual(TEXT("Target lock selects only an installed grid"), Layer->ShouldUseArmedDirectionalLocomotion(Fallback), bInstalled);
	TestEqual(TEXT("Public grid fallback"), Grid == Fallback, !bInstalled);
	if (bInstalled)
	{
		if (!TestTrue(TEXT("Own 36-sample grid"), Grid && Grid->GetFName() == TEXT("BS_ElementalistDirectionalPack")
			&& Grid->GetBlendSamples().Num() == 36)) return false;
		auto* Interface = IAnimClassInterface::GetFromClass(Layer->GetClass());
		if (!TestNotNull(TEXT("Linked graph"), Interface)) return false;
		TArray<FAnimNode_BlendSpacePlayerBase*> Nodes;
		for (FStructProperty* Property : Interface->GetAnimNodeProperties())
		{
			if (!Property || !Property->Struct->IsChildOf(FAnimNode_BlendSpacePlayerBase::StaticStruct())) continue;
			auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendSpacePlayerBase>(Layer);
			if (Node->GetBlendSpace() == Grid) Nodes.Add(Node);
		}
		if (!TestEqual(TEXT("One directional player"), Nodes.Num(), 1)) return false;
		Move->bOrientRotationToMovement = false;
		Move->bUseControllerDesiredRotation = false;
		F.Player->SetActorRotation(FRotator::ZeroRotator);
		for (int32 Yaw = -135; Yaw <= 180; Yaw += 45)
		{
			const FVector Direction = FRotator(0, Yaw, 0).Vector();
			Move->Velocity = Direction * 260.;
			for (int32 Frame = 0; Frame < 12; ++Frame)
			{
				F.Player->AddMovementInput(Direction, 1.f, true);
				F.Tick(1);
			}
			const auto Position = Nodes[0]->GetPosition();
			TestTrue(FString::Printf(TEXT("Movement drives direction %d (speed %.1f, angle %.1f)"), Yaw, Position.X, Position.Y), Position.X > 80.
				&& FMath::Abs(FMath::FindDeltaAngleDegrees(Position.Y, static_cast<double>(Yaw))) < 15.);
		}
		Move->StopMovementImmediately();
	}
	F.ASC->RemoveLooseGameplayTag(Lock);
	F.Tick(24);
	TestFalse(TEXT("Unlock restores normal movement"), Layer->ShouldUseArmedDirectionalLocomotion(Fallback));
	if (!bActions) return !HasAnyErrors();
	TestTrue(TEXT("Staff roll"), Profile->Roll && Profile->Roll->GetFName() == TEXT("AM_ElementalistRoll"));
	auto* Clip = FindFProperty<FObjectPropertyBase>(Layer->GetClass(), TEXT("WeaponJumpAnimation"));
	auto* Active = FindFProperty<FBoolProperty>(Layer->GetClass(), TEXT("bUseWeaponJumpPose"));
	if (!Clip || !Active) return false;
	F.Player->LaunchCharacter(FVector(0, 0, 360), true, true);
	F.Tick(2);
	TestTrue(TEXT("Staff takeoff"), Clip->GetObjectPropertyValue_InContainer(Layer) == Profile->JumpClips[0]);
	F.Tick(20);
	TestTrue(TEXT("Staff airborne loop"), Clip->GetObjectPropertyValue_InContainer(Layer) == Profile->JumpClips[2]);
	F.Tick(80);
	TestFalse(TEXT("Landing restores gait"), Active->GetPropertyValue_InContainer(Layer));
	bool bStowing = false;
	for (int32 Frame = 0; Frame < 660; ++Frame)
	{
		F.Tick(1);
		bStowing |= Profile->Stow && Mesh->GetAnimInstance()->Montage_IsPlaying(Profile->Stow);
	}
	TestTrue(TEXT("Automatic stow played the staff montage"), bStowing);
	TestEqual(TEXT("Staff returns to back"), Staff->GetAttachParentSocketName(), Staff->StowedPresentationSocket);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGElementalistFireBoltTest, "ProjectRPG.Combat.Elementalist.FireBoltLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGElementalistFireBoltTest::RunTest(const FString&)
{
	FRPGSpearShieldTestWorld F;
	if (!F.Initialize(*this)) return false;
	auto* BP = LoadClass<ARPGPlayer>(nullptr, TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
	if (!TestNotNull(TEXT("Player mesh defaults"), BP)) return false;
	F.Player->GetMesh()->SetRelativeTransform(BP->GetDefaultObject<ARPGPlayer>()->GetMesh()->GetRelativeTransform());
	auto* Staff = F.Equip(*this, TEXT("DA_Item_TrainingStaff"));
	if (!TestNotNull(TEXT("Staff"), Staff)) return false;
	const auto* Spec = F.ASC->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass());
	if (!TestTrue(TEXT("Fire Bolt grant originates on the staff"), Spec && Spec->SourceObject.Get() == Staff)) return false;
	const auto Handle = Spec->Handle;
	const auto InputTag = RPGGameplayTags::InputTag_LightAttack_GreatSword.GetTag();
	auto* Config = LoadObject<UDataAsset_InputConfig>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Input/DA_InputConfig.DA_InputConfig"));
	const auto* Context = Staff->PlayerWeaponData.WeaponInputMappingContext.Get();
	if (!TestNotNull(TEXT("Input config"), Config) || !TestNotNull(TEXT("Staff mapping"), Context)) return false;
	TestTrue(TEXT("Staff uses the shared left click action"), Context->GetFName() == TEXT("IMC_Staff")
		&& Context->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Entry)
		{
			return Entry.Key == EKeys::LeftMouseButton && Entry.Action && Entry.Action == Config->FindInputActionByTag(InputTag);
		}));
	auto Press = [&]() { F.ASC->OnAbilityInputPressed(InputTag); F.ASC->OnAbilityInputReleased(InputTag); };
	auto Active = [&]() {
		const auto* Current = F.ASC->FindAbilitySpecFromHandle(Handle);
		return Current && Current->IsActive();
	};
	auto* First = RPGElementalistTest::SpawnTarget(*F.Player);
	auto* Second = RPGElementalistTest::SpawnTarget(*F.Player, 1600.);
	if (!TestNotNull(TEXT("Nearest hostile"), First) || !TestNotNull(TEXT("Rear hostile"), Second)) return false;
	const float HP = First->Attributes()->GetCurrentHealth();
	const float RearHP = Second->Attributes()->GetCurrentHealth();
	const TCHAR* Package = TEXT("/Game/LocalRPGAnimations/Elementalist/Attack/AM_FireBolt");
	if (!FPackageName::DoesPackageExist(Package))
	{
		Press();
		TestFalse(TEXT("Missing licensed montage rejects the cast"), Active());
		F.Tick(150);
		TestEqual(TEXT("No fallback damage"), First->Attributes()->GetCurrentHealth(), HP);
		return !HasAnyErrors();
	}
	auto* Montage = LoadObject<UAnimMontage>(nullptr, *(FString(Package) + TEXT(".AM_FireBolt")));
	if (!TestNotNull(TEXT("Installed Fire Bolt"), Montage)) return false;
	const auto Silence = RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Silence);
	F.ASC->AddLooseGameplayTag(Silence);
	Press();
	TestFalse(TEXT("Silence rejects cast"), Active());
	F.ASC->RemoveLooseGameplayTag(Silence);
	F.ASC->AddLooseGameplayTag(RPGGameplayTags::Shared_Status_Death);
	Press();
	TestFalse(TEXT("Death rejects cast"), Active());
	F.ASC->RemoveLooseGameplayTag(RPGGameplayTags::Shared_Status_Death);
	Press();
	if (!TestTrue(TEXT("Fire Bolt activates"), Active())) return false;
	TestTrue(TEXT("Shared ABP plays Fire Bolt"), F.Player->GetMesh()->GetAnimInstance()->Montage_IsPlaying(Montage));
	TestEqual(TEXT("Staff held during cast"), Staff->GetAttachParentSocketName(), FName(TEXT("hand_r")));
	F.ASC->CancelAbilityHandle(Handle);
	F.Tick(150);
	TestEqual(TEXT("Early cancellation suppresses release"), First->Attributes()->GetCurrentHealth(), HP);

	Press();
	Press();
	if (!TestTrue(TEXT("Recast after cancellation"), Active())) return false;
	TSet<FObjectKey> Shots;
	int32 ReleaseFrame = -1;
	for (int32 Frame = 1; Frame <= 150; ++Frame)
	{
		F.Tick(1);
		for (TActorIterator<ARPGFireBoltProjectile> It(F.World); It; ++It)
		{
			if (It->IsHidden()) continue;
			Shots.Add(FObjectKey(*It));
			if (ReleaseFrame == -1)
			{
				ReleaseFrame = Frame;
				TestEqual(TEXT("Release precedes impact"), First->Attributes()->GetCurrentHealth(), HP);
				TestTrue(TEXT("Server owns the projectile"), It->HasAuthority() && It->GetInstigator() == F.Player);
			}
		}
	}
	TestEqual(TEXT("Duplicate input cannot spawn another bolt"), Shots.Num(), 1);
	TestTrue(TEXT("Release occurs at the authored 0.30 s cue"), ReleaseFrame >= 16 && ReleaseFrame <= 21);
	TestFalse(TEXT("Montage end retires cast"), Active());
	const float AfterHit = First->Attributes()->GetCurrentHealth();
	TestEqual(TEXT("Single unmodified Fire Bolt damage"), HP - AfterHit, 25.f);
	TestEqual(TEXT("First contact ends flight"), Second->Attributes()->GetCurrentHealth(), RearHP);

	auto* Wall = RPGElementalistTest::AddBlock(*F.World, F.Player->GetActorLocation() + FVector(500, 0, 0), FVector(5, 180, 180));
	Press();
	if (!TestTrue(TEXT("Occluded cast starts"), Active())) return false;
	F.Tick(150);
	TestEqual(TEXT("Wall intercepts bolt"), First->Attributes()->GetCurrentHealth(), AfterHit);
	Wall->Destroy();
	First->ASC()->AddLooseGameplayTag(RPGGameplayTags::Shared_Status_Invincible);
	Press();
	if (!TestTrue(TEXT("Cast toward invincible enemy starts"), Active())) return false;
	F.Tick(150);
	TestEqual(TEXT("Invincibility prevents damage"), First->Attributes()->GetCurrentHealth(), AfterHit);
	First->ASC()->RemoveLooseGameplayTag(RPGGameplayTags::Shared_Status_Invincible);
	auto* Team = Cast<AAIController>(First->GetController());
	if (!TestNotNull(TEXT("Target team controller"), Team)) return false;
	Team->SetGenericTeamId(FGenericTeamId(0));
	Press();
	if (!TestTrue(TEXT("Cast toward teammate starts"), Active())) return false;
	F.Tick(150);
	TestEqual(TEXT("Teammate takes no damage"), First->Attributes()->GetCurrentHealth(), AfterHit);
	Team->SetGenericTeamId(FGenericTeamId(1));
	Press();
	if (!TestTrue(TEXT("Cast starts before gear change"), Active()) || !F.Equip(*this, TEXT("DA_Item_BowPlaceholder"))) return false;
	F.Tick(150);
	TestNull(TEXT("Gear switch retires grant"), F.ASC->FindAbilitySpecFromHandle(Handle));
	TestEqual(TEXT("Switch before release cannot deal damage"), First->Attributes()->GetCurrentHealth(), AfterHit);
	if (!F.Equip(*this, TEXT("DA_Item_TrainingStaff"))) return false;
	Press();
	F.Tick(28);
	int32 InFlight = 0;
	for (TActorIterator<ARPGFireBoltProjectile> It(F.World); It; ++It)
		if (It->GetInstigator() == F.Player && !It->IsHidden()) ++InFlight;
	if (!TestEqual(TEXT("Bolt already in flight when staff is removed"), InFlight, 1)
		|| !F.Equip(*this, TEXT("DA_Item_GreatSword"))) return false;
	F.Tick(150);
	TestEqual(TEXT("In-flight bolt cannot use a retired staff grant"), First->Attributes()->GetCurrentHealth(), AfterHit);
	TestEqual(TEXT("No secondary hits"), Second->Attributes()->GetCurrentHealth(), RearHP);
	return !HasAnyErrors();
}

#endif
