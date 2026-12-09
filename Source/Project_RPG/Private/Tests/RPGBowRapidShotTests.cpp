#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Skill/RPGBowRapidShotAbility.h"
#include "AIController.h"
#include "Ability/Player/RPGGameplayAbility_WeaponStance.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "RPGGameplayTags.h"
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
#include "Item/RPGBowRapidArrowProjectile.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowRapidShotLifecycle,
	"ProjectRPG.Combat.Bow.RapidShotLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowRapidShotLifecycle::RunTest(const FString&)
{
	const TCHAR* RapidPackage = TEXT("/Game/LocalRPGAnimations/Bow/Skills/RapidShot/DA_Skill_BowRapidShot");
	if (!FPackageName::DoesPackageExist(RapidPackage))
	{
		AddInfo(TEXT("Optional licensed rapid graph absent; no class grant is installed."));
		TestNull(TEXT("Native unbound rapid class cannot supply a skill definition"),
			GetDefault<URPGBowRapidShotAbility>()->GetSkillDefinition());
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
	if (!TestTrue(TEXT("Both independent Bow skills"), Class && Class->Skills.Num() >= 2
		&& Class->AllowedWeaponTypes.Num() == 1 && Class->AllowedWeaponTypes[0] == ERPGGladiatorWeaponType::Bow
		&& Class->DefaultSkillSlots.IsEmpty() && !Class->IdentityAbility)) return false;
	const auto* Skill = Class->Skills[1].Definition.Get();
	const auto AbilityClass = Class->Skills[1].AbilityClass;
	if (!TestTrue(TEXT("In-place upper-body class skill definition"), Skill && Skill->SkillMontage
		&& !Skill->SkillMontage->HasRootMotion() && Skill->SkillMontage->IsValidSlot(TEXT("UpperBodySlot"))
		&& !Skill->SkillMontage->IsValidSlot(TEXT("FullBodySlot")) && AbilityClass
		&& AbilityClass->IsChildOf(URPGBowRapidShotAbility::StaticClass()))) return false;
	TestTrue(TEXT("Rapid and retreat are not weapon grants"),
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
	FGameplayAbilitySpec Stance(URPGGameplayAbility_WeaponStance::StaticClass(), 1);
	Stance.SourceObject = Player;
	Stance.GetDynamicSpecSourceTags().AddTag(RPGGameplayTags::InputTag_EquipWeapon);
	ASC->GiveAbility(Stance);
	auto* Weapon = World->SpawnActor<ARPGPlayerWeapon>(Bow, Player->GetActorLocation(), FRotator::ZeroRotator, Params);
	auto* Equipment = Player->FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
	auto* SnapshotsProperty = Equipment ? FindFProperty<FArrayProperty>(Equipment->GetClass(), TEXT("EquipmentSnapshots")) : nullptr;
	if (!TestNotNull(TEXT("Actual bow actor"), Weapon) || !TestNotNull(TEXT("Equipment snapshot fixture"), SnapshotsProperty)) return false;
	auto* Snapshots = SnapshotsProperty->ContainerPtrToValuePtr<TArray<FRPGEquipmentSnapshot>>(Equipment);
	FRPGEquipmentSnapshot Snapshot;
	Snapshot.ItemId = FGuid::NewGuid();
	Snapshot.DefinitionId = FPrimaryAssetId(TEXT("RPGItemDefinition"), TEXT("BowRapidFixture"));
	Snapshot.DefinitionVersion = 1;
	Snapshot.SlotType = EEquipmentSlotType::Weapon_Primary_R;
	Snapshot.WeaponType = ERPGGladiatorWeaponType::Bow;
	Snapshot.WeaponHandType = EWeaponHandType::TwoHand;
	Snapshot.EquippedActor = Weapon;
	Snapshots->Add(Snapshot);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	auto* Loadout = Player->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
	if (!TestNotNull(TEXT("Loadout"), Loadout)) return false;
	Loadout->RefreshLoadout();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	ASC->AddLooseGameplayTag(RPGGameplayTags::Player_Status_TargetLock);
	Player->SetActorRotation(FRotator::ZeroRotator);

	uint64 Frame = GFrameCounter;
	TSet<TWeakObjectPtr<ARPGBowRapidArrowProjectile>> Seen;
	bool bMove = false;
	bool bMovingUpperBody = false;
	float LastFootY = 0.f, FootMin = MAX_flt, FootMax = -MAX_flt;
	auto* ActualAnim = Cast<URPGPlayerAnimInstance>(Player->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("Shared player ABP"), ActualAnim)) return false;
	if (!TestNotNull(TEXT("Actual Bow AnimLayer"), Player->GetMesh()->GetLinkedAnimLayerInstanceByClass(
		Weapon->PlayerWeaponData.WeaponAnimLayerToLink.Get()))) return false;
	auto Tick = [&](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> Guard(GFrameCounter, Frame);
			if (bMove) Player->AddMovementInput(FVector::YAxisVector, 1.f, true);
			World->Tick(LEVELTICK_All, 1.f/60.f);
			if (bMove && ActualAnim->GetSlotMontageLocalWeight(TEXT("UpperBodySlot")) > .8f
				&& ActualAnim->GetSlotMontageLocalWeight(TEXT("FullBodySlot")) < .01f
				&& Player->GetVelocity().Size2D() > 100.f)
			{
				bMovingUpperBody = true;
				LastFootY = Player->GetMesh()->GetSocketTransform(TEXT("foot_l"), RTS_Component).GetLocation().Y;
				FootMin = FMath::Min(FootMin, LastFootY);
				FootMax = FMath::Max(FootMax, LastFootY);
			}
			for (TActorIterator<ARPGBowRapidArrowProjectile> It(World); It; ++It)
				if (IsValid(*It))
				{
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
	auto* Instance = Cast<URPGBowRapidShotAbility>(Spec->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Skill instance"), Instance)) return false;
	TestTrue(TEXT("Source is the Pawn class owner, not the weapon"), Spec->SourceObject.Get() == Player);
	TestFalse(TEXT("Acquired but unslotted cannot activate"), ASC->TryActivateAbility(Handle));
	if (!TestTrue(TEXT("Restore both explicit combat slots"), Slots->InitializeSkillSlotsFromRecord(Generation, Profile->SkillSlots, Error))) return false;

	Params.Owner = nullptr; Params.Instigator = nullptr;
	const FVector Start = Player->GetActorLocation();
	auto* Target = World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(Start + FVector(350, 0, 0), FRotator::ZeroRotator, Params);
	auto* Enemy = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Target"), Target) || !TestNotNull(TEXT("Enemy"), Enemy)) return false;
	Enemy->SetGenericTeamId(FGenericTeamId(1));
	Enemy->Possess(Target);
	CastChecked<UCapsuleComponent>(Target->GetRootComponent())->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	const float HP = Target->Attributes()->GetCurrentHealth();

	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	TestFalse(TEXT("Wrong or absent active bow rejects rapid shot"), ASC->TryActivateAbility(Handle));
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	auto Press = [&]() { Slots->BeginUseSkillSlot(1); Slots->EndUseSkillSlot(1); };
	const int32 MontageTicks = FMath::CeilToInt(Skill->SkillMontage->GetPlayLength() * 60.f);
	Press();
	if (!TestTrue(TEXT("Second class quickslot begins rapid shot"), Instance->IsActive())) return false;
	Press(); // Duplicate input must not restart the montage, cost or burst.
	Tick(MontageTicks + 30);
	AddInfo(FString::Printf(TEXT("Rapid stationary HP %.2f -> %.2f seen=%d"), HP, Target->Attributes()->GetCurrentHealth(), Seen.Num()));
	TestEqual(TEXT("Three distinct release actors"), Seen.Num(), 3);
	TestEqual(TEXT("Three independent approved game hits"), Target->Attributes()->GetCurrentHealth(), HP - 45.f);
	TestFalse(TEXT("Montage completed cleanly"), Instance->IsActive());
	TestTrue(TEXT("Class definition owns cooldown"), Instance->GetCooldownTimeRemaining(ASC->AbilityActorInfo.Get()) > 0.f);
	Press();
	TestFalse(TEXT("Cooldown rejects repeat"), Instance->IsActive());
	auto WaitCooldown = [&]() { Tick(FMath::CeilToInt((Skill->BaseCooldown + 1.f) * 60.f)); };

	WaitCooldown();
	Seen.Reset();
	const float AfterHP = Target->Attributes()->GetCurrentHealth();
	Press();
	if (!TestTrue(TEXT("Skill can be reused after cooldown"), Instance->IsActive())) return false;
	ASC->CancelAbilityHandle(Handle);
	Tick(MontageTicks + 15);
	TestFalse(TEXT("Cancellation stops cast"), Instance->IsActive());
	TestEqual(TEXT("No release from cancelled montage"), Seen.Num(), 0);
	TestEqual(TEXT("Cancelled cast produces no damage"), Target->Attributes()->GetCurrentHealth(), AfterHP);

	WaitCooldown();
	Seen.Reset();
	Press();
	if (!TestTrue(TEXT("Burst begins before midcast cancel"), Instance->IsActive())) return false;
	for (int32 I=0; I<MontageTicks && Seen.IsEmpty(); ++I) Tick(1);
	TestEqual(TEXT("Exactly one first release before cancellation"), Seen.Num(), 1);
	ASC->CancelAbilityHandle(Handle);
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Later release cues are not executed after cancel"), Seen.Num(), 1);
	TestEqual(TEXT("In-flight cancelled arrow cannot hit"), Target->Attributes()->GetCurrentHealth(), AfterHP);

	WaitCooldown();
	Seen.Reset();
	Press();
	if (!TestTrue(TEXT("Burst begins before equipment revocation"), Instance->IsActive())) return false;
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Revoked active weapon suppresses release"), Seen.Num(), 0);
	TestEqual(TEXT("Revoked cast produces no damage"), Target->Attributes()->GetCurrentHealth(), AfterHP);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);

	WaitCooldown();
	Seen.Reset();
	Target->SetActorLocation(Start + FVector(1700.f,-1200.f,0.f));
	bMove = true;
	Tick(24);
	const FVector BeforeMove = Player->GetActorLocation();
	Press();
	if (!TestTrue(TEXT("Movement does not block rapid shot"), Instance->IsActive())) return false;
	Tick(MontageTicks);
	bMove = false;
	Tick(30);
	AddInfo(FString::Printf(TEXT("Rapid moving distance %.2f feet %.2f arrows %d"), (Player->GetActorLocation()-BeforeMove).Size2D(), FootMax-FootMin, Seen.Num()));
	TestTrue(TEXT("Upper-body montage and physical gait run simultaneously"), bMovingUpperBody);
	TestTrue(TEXT("Lower-body foot pose changes during montage"), FootMax - FootMin > 5.f);
	TestTrue(TEXT("Capsule continues to move without root motion"), Player->GetActorLocation().Y > BeforeMove.Y + 100.f);
	TestEqual(TEXT("Movement preserves all three release cues"), Seen.Num(), 3);
	TestFalse(TEXT("Moving rapid cast completes"), Instance->IsActive());
	return true;
}

#endif
