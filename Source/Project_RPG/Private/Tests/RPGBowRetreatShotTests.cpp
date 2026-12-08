#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Skill/RPGBowRetreatShotAbility.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Component/UI/QuickSlotComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/RPGBowRetreatArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "PlayerClass/Development/RPGPlayerClassDevelopmentProfile.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Skill/RPGSkillDefinition.h"
#include "Tests/RPGSkillDamageSecurityTestFixture.h"
#include "Tests/RPGTestWorldCleanup.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowRetreatShotLifecycle,
	"ProjectRPG.Combat.Bow.RetreatShotLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowRetreatShotLifecycle::RunTest(const FString&)
{
	const TCHAR* ProfilePackage = TEXT("/Game/LocalRPGAnimations/Bow/Skills/RetreatShot/DA_Bow_Development");
	if (!FPackageName::DoesPackageExist(ProfilePackage))
	{
		AddInfo(TEXT("Optional licensed retreat graph absent; no class grant is installed."));
		TestNull(TEXT("Native unbound class cannot supply a skill definition"),
			GetDefault<URPGBowRetreatShotAbility>()->GetSkillDefinition());
		return true;
	}
	auto* Profile = LoadObject<URPGPlayerClassDevelopmentProfile>(nullptr,
		TEXT("/Game/LocalRPGAnimations/Bow/Skills/RetreatShot/DA_Bow_Development.DA_Bow_Development"));
	auto* Bow = LoadClass<ARPGPlayerWeapon>(nullptr,
		TEXT("/Game/Blueprints/Weapon/BP_PlayerBow.BP_PlayerBow_C"));
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"));
	auto* PlayerBP = LoadClass<ARPGPlayer>(nullptr, TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
	auto* Anim = LoadClass<UAnimInstance>(nullptr,
		TEXT("/Game/Blueprints/Character/Player/Anim/ABP_Player.ABP_Player_C"));
	if (!TestNotNull(TEXT("Authored Bow profile"), Profile) || !TestNotNull(TEXT("Bow weapon"), Bow)
		|| !TestNotNull(TEXT("Player mesh"), Mesh) || !TestNotNull(TEXT("Shared ABP"), Anim)
		|| !TestNotNull(TEXT("Authored player mesh transform"), PlayerBP)) return false;
	FRPGPlayerSkillRestoreData Record;
	FText Error;
	if (!TestTrue(TEXT("Explicit development restore validates"), Profile->BuildRestoreData(Record, Error))) return false;
	auto* Class = Profile->ClassDefinition.Get();
	if (!TestTrue(TEXT("Independent Bow class and first skill"), Class && (Class->Skills.Num() == 1 || Class->Skills.Num() == 2)
		&& Class->AllowedWeaponTypes.Num() == 1 && Class->AllowedWeaponTypes[0] == ERPGGladiatorWeaponType::Bow
		&& Class->DefaultSkillSlots.IsEmpty() && !Class->IdentityAbility)) return false;
	const auto* Skill = Class->Skills[0].Definition.Get();
	const auto AbilityClass = Class->Skills[0].AbilityClass;
	if (!TestTrue(TEXT("Root motion full-body skill definition"), Skill && Skill->SkillMontage
		&& Skill->SkillMontage->HasRootMotion() && AbilityClass
		&& AbilityClass->IsChildOf(URPGBowRetreatShotAbility::StaticClass()))) return false;
	TestTrue(TEXT("Retreat is not a second weapon grant"),
		Bow->GetDefaultObject<ARPGPlayerWeapon>()->PlayerWeaponData.SpecialWeaponAbilities.IsEmpty());

	const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass()),
		nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	const uint64 PreviousFrame = GFrameCounter;
	ON_SCOPE_EXIT { RPGTestWorld::Destroy(World); GFrameCounter = PreviousFrame; };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	auto* Floor = World->SpawnActor<AActor>();
	auto* FloorBox = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(FloorBox);
	Floor->AddInstanceComponent(FloorBox);
	FloorBox->SetBoxExtent(FVector(2000, 2000, 50));
	FloorBox->SetCollisionProfileName(TEXT("BlockAll"));
	FloorBox->RegisterComponent();
	Floor->SetActorLocation(FVector(0, 0, -50));

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Player = World->SpawnActor<ARPGPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator, Params);
	auto* Controller = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Team controller"), Controller)) return false;
	Controller->SetGenericTeamId(FGenericTeamId(0));
	auto* ControllerProperty = FindFProperty<FObjectProperty>(APawn::StaticClass(), TEXT("Controller"));
	if (!TestNotNull(TEXT("Fixture controller"), ControllerProperty)) return false;
	ControllerProperty->SetObjectPropertyValue_InContainer(Player, Controller);
	Controller->SetPawn(Player);
	Controller->SetControlRotation(FRotator::ZeroRotator);
	Player->GetMesh()->SetSkeletalMesh(Mesh);
	Player->GetMesh()->SetRelativeTransform(PlayerBP->GetDefaultObject<ARPGPlayer>()->GetMesh()->GetRelativeTransform());
	Player->GetMesh()->SetAnimInstanceClass(Anim);
	Player->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	auto* Movement = Player->GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->SetMovementMode(MOVE_Falling);
	auto* ASC = Player->GetRPGAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackSpeedAttribute(), 1.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 1.f);
	ASC->SetNumericAttributeBase(URPGAttributeSet::GetCriticalChanceAttribute(), 0.f);

	Params.Owner = Player; Params.Instigator = Player;
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(Bow, Player->GetActorLocation(), FRotator::ZeroRotator, Params);
	auto* Equipment = Player->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	auto* SnapshotsProperty = Equipment ? FindFProperty<FArrayProperty>(Equipment->GetClass(), TEXT("EquipmentSnapshots")) : nullptr;
	if (!TestNotNull(TEXT("Actual bow actor"), Weapon) || !TestNotNull(TEXT("Equipment snapshot fixture"), SnapshotsProperty)) return false;
	auto* Snapshots = SnapshotsProperty->ContainerPtrToValuePtr<TArray<FRPGEquipmentSnapshot>>(Equipment);
	FRPGEquipmentSnapshot Snapshot;
	Snapshot.ItemId = FGuid::NewGuid();
	Snapshot.DefinitionId = FPrimaryAssetId(TEXT("RPGItemDefinition"), TEXT("BowRetreatFixture"));
	Snapshot.DefinitionVersion = 1;
	Snapshot.SlotType = EEquipmentSlotType::Weapon_Primary_R;
	Snapshot.WeaponType = ERPGGladiatorWeaponType::Bow;
	Snapshot.WeaponHandType = EWeaponHandType::TwoHand;
	Snapshot.EquippedActor = Weapon;
	Snapshots->Add(Snapshot);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);

	uint64 Frame = GFrameCounter;
	TSet<TWeakObjectPtr<ARPGBowRetreatArrowProjectile>> Seen;
	FVector ReleasePosition = FVector::ZeroVector;
	auto Tick = [&](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> Guard(GFrameCounter, Frame);
			World->Tick(LEVELTICK_All, 1.f/60.f);
			for (TActorIterator<ARPGBowRetreatArrowProjectile> It(World); It; ++It)
				if (IsValid(*It))
				{
					if (Seen.IsEmpty()) ReleasePosition = Player->GetActorLocation();
					Seen.Add(*It);
				}
		}
	};
	Tick(120);
	if (!TestTrue(TEXT("Grounded physical character"), Movement->IsMovingOnGround())) return false;
	auto* Growth = Player->GetPlayerSkillComponent();
	auto* Owner = Player->FindComponentByClass<URPGPlayerClassComponent>();
	auto* Slots = Player->FindComponentByClass<UQuickSlotComponent>();
	if (!TestNotNull(TEXT("Growth"), Growth) || !TestNotNull(TEXT("Class grant owner"), Owner)
		|| !TestNotNull(TEXT("Slots"), Slots)) return false;
	const uint32 Generation = Growth->BeginClassSkillRestore(Record.ClassId);
	if (!TestTrue(TEXT("Restore acquired Bow skill"), Growth->CompleteClassSkillRestore(Generation, Class, Record, Error))) return false;
	Owner->NotifyAbilitySystemReady(*ASC, 1);
	if (!TestTrue(TEXT("Class grants applied"), Owner->GetApplyState() == ERPGPlayerClassApplyState::Applied)) return false;
	const auto* Spec = ASC->FindAbilitySpecFromClass(AbilityClass);
	if (!TestNotNull(TEXT("Class-owned spec"), Spec)) return false;
	const FGameplayAbilitySpecHandle Handle = Spec->Handle;
	auto* Instance = Cast<URPGBowRetreatShotAbility>(Spec->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Skill instance"), Instance)) return false;
	TestTrue(TEXT("Source is the Pawn class owner, not the weapon"), Spec->SourceObject.Get() == Player);
	TestFalse(TEXT("Acquired but unslotted cannot activate"), ASC->TryActivateAbility(Handle));
	if (!TestTrue(TEXT("Restore first explicit combat slot"), Slots->InitializeSkillSlotsFromRecord(Generation, Profile->SkillSlots, Error))) return false;

	Params.Owner = nullptr; Params.Instigator = nullptr;
	const FVector Start = Player->GetActorLocation();
	auto* Target = World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(Start + FVector(250, 0, 0), FRotator::ZeroRotator, Params);
	auto* Enemy = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Target"), Target) || !TestNotNull(TEXT("Enemy"), Enemy)) return false;
	Enemy->SetGenericTeamId(FGenericTeamId(1));
	Enemy->Possess(Target);
	CastChecked<UCapsuleComponent>(Target->GetRootComponent())->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	const float HP = Target->Attributes()->GetCurrentHealth();

	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	TestFalse(TEXT("Wrong or absent active bow rejects retreat"), ASC->TryActivateAbility(Handle));
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	auto Press = [&]() { Slots->BeginUseSkillSlot(0); Slots->EndUseSkillSlot(0); };
	Press();
	if (!TestTrue(TEXT("First class quickslot begins retreat"), Instance->IsActive())) return false;
	Press(); // no second execution while active
	const int32 MontageTicks = FMath::CeilToInt(Skill->SkillMontage->GetPlayLength() * 60.f);
	Tick(MontageTicks + 30);
	AddInfo(FString::Printf(TEXT("Retreat start=%s release=%s end=%s mesh=%s facing=%s HP=%f->%f"), *Start.ToString(), *ReleasePosition.ToString(), *Player->GetActorLocation().ToString(), *Player->GetMesh()->GetRelativeRotation().ToString(), *Player->GetActorRotation().ToString(), HP, Target->Attributes()->GetCurrentHealth()));
	TestTrue(TEXT("Backward root motion moved the capsule, not just the mesh"),
		Player->GetActorLocation().X < Start.X - 20.f && FMath::Abs(Player->GetActorLocation().Y - Start.Y) < 60.f);
	TestEqual(TEXT("One release, including on duplicate input"), Seen.Num(), 1);
	TestTrue(TEXT("Release while retreating"), ReleasePosition.X < Start.X - 10.f && ReleasePosition.X > Player->GetActorLocation().X + 10.f);
	TestTrue(TEXT("Approved projectile reduces opponent HP"), Target->Attributes()->GetCurrentHealth() < HP);
	TestFalse(TEXT("Montage completed cleanly"), Instance->IsActive());
	TestTrue(TEXT("Class definition owns cooldown"), Instance->GetCooldownTimeRemaining(ASC->AbilityActorInfo.Get()) > 0.f);
	Press();
	TestFalse(TEXT("Cooldown rejects repeat"), Instance->IsActive());

	Tick(FMath::CeilToInt((Skill->BaseCooldown + 1.f) * 60.f));
	Seen.Reset();
	const float AfterHP = Target->Attributes()->GetCurrentHealth();
	Press();
	if (!TestTrue(TEXT("Skill can be reused after cooldown"), Instance->IsActive())) return false;
	ASC->CancelAbilityHandle(Handle);
	Tick(MontageTicks + 15);
	TestFalse(TEXT("Cancellation stops cast"), Instance->IsActive());
	TestEqual(TEXT("No release from cancelled montage"), Seen.Num(), 0);
	TestEqual(TEXT("Cancelled cast produces no damage"), Target->Attributes()->GetCurrentHealth(), AfterHP);

	Tick(FMath::CeilToInt((Skill->BaseCooldown + 1.f) * 60.f));
	const FVector WallStart = Player->GetActorLocation();
	auto* Wall = World->SpawnActor<AActor>();
	auto* WallBox = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(WallBox);
	Wall->AddInstanceComponent(WallBox);
	WallBox->SetBoxExtent(FVector(12, 150, 150));
	WallBox->SetCollisionProfileName(TEXT("BlockAll"));
	WallBox->RegisterComponent();
	Wall->SetActorLocation(WallStart - FVector(125, 0, 0));
	Seen.Reset();
	Press();
	if (!TestTrue(TEXT("Retreat by a wall starts"), Instance->IsActive())) return false;
	Tick(MontageTicks + 30);
	const float WallFront = Wall->GetActorLocation().X + 12.f;
	TestTrue(TEXT("Capsule retreats but does not cross the blocking wall"),
		Player->GetActorLocation().X < WallStart.X - 15.f
		&& Player->GetActorLocation().X >= WallFront + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() - 3.f);
	TestEqual(TEXT("One shot even when rearward movement is obstructed"), Seen.Num(), 1);
	return true;
}

#endif
