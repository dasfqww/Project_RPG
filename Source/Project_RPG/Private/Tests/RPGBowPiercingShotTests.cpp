#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Skill/RPGBowPiercingShotAbility.h"
#include "Ability/Skill/RPGBowFocusAimAbility.h"
#include "AIController.h"
#include "Ability/Player/RPGGameplayAbility_WeaponStance.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "AnimInstance/Player/RPGPlayerAnimInstance.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "RPGGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Component/Combat/RPGCombatContributionComponent.h"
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
#include "Item/RPGBowPiercingArrowProjectile.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PlayerClass/Development/RPGPlayerClassDevelopmentProfile.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "Skill/RPGSkillDefinition.h"
#include "Tests/RPGSkillDamageSecurityTestFixture.h"
#include "Tests/RPGBowStreamTest.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowPiercingShotLifecycle,
	"ProjectRPG.Combat.Bow.PiercingShotLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowPiercingShotLifecycle::RunTest(const FString&)
{
	const TCHAR* PiercingPackage = TEXT("/Game/LocalRPGAnimations/Bow/Skills/PiercingShot/DA_Skill_BowPiercingShot");
	if (!FPackageName::DoesPackageExist(PiercingPackage))
	{
		AddInfo(TEXT("Optional licensed piercing graph absent; no class grant is installed."));
		TestNull(TEXT("Native unbound piercing class cannot supply a skill definition"),
			GetDefault<URPGBowPiercingShotAbility>()->GetSkillDefinition());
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
	if (!TestTrue(TEXT("Three independent Bow skills"), Class && Class->Skills.Num() >= 3
		&& Class->AllowedWeaponTypes.Num() == 1 && Class->AllowedWeaponTypes[0] == ERPGGladiatorWeaponType::Bow
		&& Class->DefaultSkillSlots.IsEmpty())) return false;
	const auto* Skill = Class->Skills[2].Definition.Get();
	const auto AbilityClass = Class->Skills[2].AbilityClass;
	if (!TestTrue(TEXT("In-place upper-body class skill definition"), Skill && Skill->SkillMontage
		&& !Skill->SkillMontage->HasRootMotion() && Skill->SkillMontage->IsValidSlot(TEXT("UpperBodySlot"))
		&& !Skill->SkillMontage->IsValidSlot(TEXT("FullBodySlot")) && AbilityClass
		&& AbilityClass->IsChildOf(URPGBowPiercingShotAbility::StaticClass()))) return false;
	TestTrue(TEXT("Piercing is not a weapon grant"),
		Bow->GetDefaultObject<ARPGPlayerWeapon>()->PlayerWeaponData.SpecialWeaponAbilities.IsEmpty());

	FRPGBowStreamTest Fixture;
	auto* World = Fixture.CreateWorld();
	if (!TestNotNull(TEXT("World with game instance"), World)) return false;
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
	Snapshot.DefinitionId = FPrimaryAssetId(TEXT("RPGItemDefinition"), TEXT("BowPiercingFixture"));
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
	TSet<TWeakObjectPtr<ARPGBowPiercingArrowProjectile>> Seen;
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
			for (TActorIterator<ARPGBowPiercingArrowProjectile> It(World); It; ++It)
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
	auto* Instance = Cast<URPGBowPiercingShotAbility>(Spec->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Skill instance"), Instance)) return false;
	TestTrue(TEXT("Source is the Pawn class owner, not the weapon"), Spec->SourceObject.Get() == Player);
	TestFalse(TEXT("Acquired but unslotted cannot activate"), ASC->TryActivateAbility(Handle));
	if (!TestTrue(TEXT("Restore three explicit combat slots"), Slots->InitializeSkillSlotsFromRecord(Generation, Profile->SkillSlots, Error))) return false;

	Params.Owner = nullptr; Params.Instigator = nullptr;
	const FVector Start = Player->GetActorLocation();

	auto SpawnTarget = [&](float X, float Y, uint8 Team) -> ARPGSkillDamageSecurityTestPawn*
	{
		auto* Target = World->SpawnActor<ARPGSkillDamageSecurityTestPawn>(Start + FVector(X,Y,0), FRotator::ZeroRotator, Params);
		auto* Enemy = World->SpawnActor<AAIController>();
		if (!Target || !Enemy) return nullptr;
		Enemy->SetGenericTeamId(FGenericTeamId(Team));
		Enemy->Possess(Target);
		auto* Caps = CastChecked<UCapsuleComponent>(Target->GetRootComponent());
		Caps->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Caps->SetGenerateOverlapEvents(true);
		return Target;
	};
	auto* First = SpawnTarget(350, 0, 1);
	auto* Second = SpawnTarget(650, 0, 1);
	auto* Third = SpawnTarget(950, 0, 1);
	auto* Fourth = SpawnTarget(1250, 0, 1);
	auto* OffLine = SpawnTarget(650, 250, 1);
	if (!First || !Second || !Third || !Fourth || !OffLine) return false;
	auto* Meter = NewObject<URPGCombatContributionComponent>(First);
	First->AddInstanceComponent(Meter);
	Meter->RegisterComponent();
	FRPGCombatContributionReceiverProfile ReceiverProfile;
	ReceiverProfile.bEnabled = true;
	if (!TestTrue(TEXT("Ordinary target has an active meter"), Meter->ConfigureForNewAttempt(ReceiverProfile)
		&& Meter->GetContributionState().bEnabled)) return false;
	// Two overlapping components of the same actor must consume one target only.
	auto* ExtraCapsule = NewObject<UCapsuleComponent>(First);
	First->AddInstanceComponent(ExtraCapsule);
	ExtraCapsule->SetupAttachment(First->GetRootComponent());
	ExtraCapsule->InitCapsuleSize(18.f, 58.f);
	ExtraCapsule->SetCollisionObjectType(ECC_Pawn);
	ExtraCapsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtraCapsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	ExtraCapsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	ExtraCapsule->SetGenerateOverlapEvents(true);
	ExtraCapsule->RegisterComponent();
	auto HP = [](ARPGSkillDamageSecurityTestPawn* Target) { return Target->Attributes()->GetCurrentHealth(); };

	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	TestFalse(TEXT("Wrong or absent active bow rejects piercing shot"), ASC->TryActivateAbility(Handle));
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	auto Press = [&]() { Slots->BeginUseSkillSlot(2); Slots->EndUseSkillSlot(2); };
	const int32 MontageTicks = FMath::CeilToInt(Skill->SkillMontage->GetPlayLength() * 60.f);
	auto WaitCooldown = [&]() { Tick(FMath::CeilToInt((Skill->BaseCooldown + 1.f) * 60.f)); };
	Press();
	if (!TestTrue(TEXT("Third class quickslot begins piercing shot"), Instance->IsActive())) return false;
	Press();
	Tick(MontageTicks + 15);
	AddInfo(FString::Printf(TEXT("Piercing HP %.2f/%.2f/%.2f/%.2f/offline %.2f arrows=%d"),
		HP(First),HP(Second),HP(Third),HP(Fourth),HP(OffLine),Seen.Num()));
	TestEqual(TEXT("One release actor"), Seen.Num(), 1);
	TestEqual(TEXT("First target receives exactly one hit"), HP(First), 945.f);
	TestEqual(TEXT("Rescue practice stagger does not affect ordinary targets"), Meter->GetContributionState().Stagger, 0.f);
	TestEqual(TEXT("Second target receives exactly one hit"), HP(Second), 945.f);
	TestEqual(TEXT("Third target receives exactly one hit"), HP(Third), 945.f);
	TestEqual(TEXT("Fourth target is beyond cast budget"), HP(Fourth), 1000.f);
	TestEqual(TEXT("Off-line target is untouched"), HP(OffLine), 1000.f);
	TestFalse(TEXT("Montage completed cleanly"), Instance->IsActive());
	Press();
	TestFalse(TEXT("Cooldown rejects repeat"), Instance->IsActive());

	WaitCooldown();
	Seen.Reset();
	Press();
	if (!TestTrue(TEXT("Skill can be reused after cooldown"), Instance->IsActive())) return false;
	ASC->CancelAbilityHandle(Handle);
	Tick(MontageTicks + 15);
	TestEqual(TEXT("No release from cancelled montage"), Seen.Num(), 0);
	TestEqual(TEXT("Cancelled cast produces no damage"), HP(First), 945.f);

	WaitCooldown();
	Seen.Reset();
	Press();
	for (int32 I=0; I<MontageTicks && Seen.IsEmpty(); ++I) Tick(1);
	TestEqual(TEXT("One release before cancellation"), Seen.Num(), 1);
	ASC->CancelAbilityHandle(Handle);
	Tick(MontageTicks + 15);
	TestEqual(TEXT("In-flight cancelled shot cannot hit"), HP(First), 945.f);
	TestEqual(TEXT("In-flight cancellation preserves subsequent target"), HP(Second), 945.f);

	WaitCooldown();
	Seen.Reset();
	Press();
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Revoked active weapon suppresses release"), Seen.Num(), 0);
	TestEqual(TEXT("Revoked cast produces no damage"), HP(First), 945.f);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);

	WaitCooldown();
	auto* Wall = World->SpawnActor<AActor>();
	auto* WallBox = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(WallBox);
	Wall->AddInstanceComponent(WallBox);
	WallBox->SetBoxExtent(FVector(20,100,100));
	WallBox->SetCollisionProfileName(TEXT("BlockAll"));
	WallBox->RegisterComponent();
	Wall->SetActorLocation(Start + FVector(500,0,0));
	Seen.Reset();
	Press();
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Near target hit before world blocker"), HP(First), 890.f);
	TestEqual(TEXT("World blocker prevents following damage"), HP(Second), 945.f);
	TestEqual(TEXT("Blocked shot cannot hit further targets"), HP(Third), 945.f);
	Wall->Destroy();

	WaitCooldown();
	auto* Ally = SpawnTarget(500, 0, 0);
	if (!Ally) return false;
	Press();
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Near target hit before friendly blocker"), HP(First), 835.f);
	TestEqual(TEXT("Friendly target takes no damage"), HP(Ally), 1000.f);
	TestEqual(TEXT("Friendly blocker preserves subsequent enemy"), HP(Second), 945.f);
	Ally->Destroy();

	WaitCooldown();
	First->GetAbilitySystemComponent()->AddLooseGameplayTag(RPGGameplayTags::Shared_Status_Invincible);
	Press();
	Tick(MontageTicks + 15);
	TestEqual(TEXT("Invincible target does not take damage"), HP(First), 835.f);
	TestEqual(TEXT("Next hostile target takes one hit"), HP(Second), 890.f);
	TestEqual(TEXT("Third hostile target takes one hit"), HP(Third), 890.f);
	TestEqual(TEXT("Rejected hostile contact still consumes a distinct-target budget slot"), HP(Fourth), 1000.f);
	First->GetAbilitySystemComponent()->RemoveLooseGameplayTag(RPGGameplayTags::Shared_Status_Invincible);

	WaitCooldown();
	Seen.Reset();
	// Keep movement parallel to the target line to test shared upper-body evaluation.
	First->SetActorLocation(Start + FVector(1700,-1200,0));
	Second->SetActorLocation(Start + FVector(1700,-1400,0));
	Third->SetActorLocation(Start + FVector(1700,-1600,0));
	bMove = true;
	Tick(24);
	const FVector BeforeMove = Player->GetActorLocation();
	Press();
	if (!TestTrue(TEXT("Movement does not block piercing shot"), Instance->IsActive())) return false;
	Tick(MontageTicks);
	bMove = false;
	Tick(30);
	TestTrue(TEXT("Upper body montage and physical gait run simultaneously"), bMovingUpperBody);
	TestTrue(TEXT("Lower-body foot pose changes"), FootMax - FootMin > 5.f);
	TestTrue(TEXT("Physical capsule continues moving"), Player->GetActorLocation().Y > BeforeMove.Y + 100.f);
	TestEqual(TEXT("Movement preserves single release"), Seen.Num(), 1);
	TestFalse(TEXT("Moving cast completes"), Instance->IsActive());

	// Exercise the authored identity through the same input and class restore as the third slot.
	if (Class->IdentityAbility == URPGBowFocusAimAbility::StaticClass())
	{
		const auto FocusPath = IRPGWeaponMontageSource::PathForPackage(TEXT("/Game/LocalRPGAnimations/Bow/Aim/AM_BowFocusAim"));
		if (!Fixture.WaitForPose(*this, FocusPath)) return false;
		const auto* FocusSpec = ASC->FindAbilitySpecFromClass(Class->IdentityAbility);
		if (!TestNotNull(TEXT("Class owns the focused aim grant"), FocusSpec)) return false;
		const auto FocusHandle = FocusSpec->Handle;
		TestTrue(TEXT("Identity is bound independently of combat slots"),
			FocusSpec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_IdentitySkill));
		TestTrue(TEXT("Bow class grant accepts the configured controller identity action"),
			FocusSpec->GetDynamicSpecSourceTags().HasTagExact(RPGGameplayTags::InputTag_MustBeHeld_Charge_IdentitySkill));
		const auto AimingTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.Identity.Bow.Aiming"));
		const auto ReadyTag = FGameplayTag::RequestGameplayTag(TEXT("Player.Status.Identity.Bow.Aiming.Ready"));
		auto BeginFocus = [&]()
		{
			ASC->OnAbilityInputPressed(RPGGameplayTags::InputTag_MustBeHeld_Charge_IdentitySkill);
			ASC->OnAbilityInputReleased(RPGGameplayTags::InputTag_MustBeHeld_Charge_IdentitySkill);
		};
		WaitCooldown();
		Player->SetActorLocation(Start);
		Tick(5);
		First->SetActorLocation(Start + FVector(350,0,0));
		Second->SetActorLocation(Start + FVector(650,0,0));
		Third->SetActorLocation(Start + FVector(950,0,0));
		Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
		TestFalse(TEXT("Identity requires the active Bow"), ASC->TryActivateAbility(FocusHandle));
		Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
		BeginFocus();
		TestTrue(TEXT("Identity input starts the aim stance"), ASC->HasMatchingGameplayTag(AimingTag));
		UAnimMontage* AimMontage = nullptr;
		if (FPackageName::DoesPackageExist(FocusPath.GetLongPackageName()))
		{
			AimMontage = IRPGWeaponMontageSource::FindReadyMontage(FocusPath);
			TestTrue(TEXT("Focus starts the authored upper-body montage"), AimMontage && ASC->GetCurrentMontage() == AimMontage);
		}
		Tick(20);
		TestFalse(TEXT("Windup cannot award an early bonus"), ASC->HasMatchingGameplayTag(ReadyTag));
		Player->SetActorLocation(Start + FVector(0,120,0));
		Tick(6);
		TestFalse(TEXT("Large displacement breaks the aim stance"), ASC->HasMatchingGameplayTag(AimingTag));
		Player->SetActorLocation(Start);
		Tick(5);
		BeginFocus();
		Tick(75);
		TestTrue(TEXT("Stationary aim arms one precision shot"), ASC->HasMatchingGameplayTag(ReadyTag));
		const float BeforeFocus = HP(First), BeforeSecond = HP(Second);
		Press();
		TestTrue(TEXT("Ready aim permits third-slot commit"), Instance->IsActive());
		TestFalse(TEXT("Commit consumes stance immediately"), ASC->HasMatchingGameplayTag(AimingTag));
		if (AimMontage) TestTrue(TEXT("Shot montage takes over after focus consumption"), ASC->GetCurrentMontage() == Skill->SkillMontage);
		Tick(MontageTicks + 15);
		TestEqual(TEXT("Empowered first target receives integer-scaled 55 x 1.5"), HP(First), BeforeFocus - 82.f);
		TestEqual(TEXT("Same empowered shot carries its frozen multiplier"), HP(Second), BeforeSecond - 82.f);
		WaitCooldown();
		const float BeforePlain = HP(First);
		Press();
		Tick(MontageTicks + 15);
		TestEqual(TEXT("Subsequent unfocused precision shot has base damage"), HP(First), BeforePlain - 55.f);
		BeginFocus();
		Tick(75);
		Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
		Tick(4);
		TestFalse(TEXT("Losing the active Bow clears aim and ready"), ASC->HasMatchingGameplayTag(AimingTag));
		Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
		BeginFocus();
		Tick(440);
		TestFalse(TEXT("Unused focus expires"), ASC->HasMatchingGameplayTag(AimingTag));
		ASC->ClearAbility(FocusHandle);
		TestFalse(TEXT("Removing the identity releases its pose"), Fixture.HasRequest(FocusPath));
		AddInfo(FString::Printf(TEXT("Focus input/windup, 82/82 game damage, next shot %.0f, movement/equipment/expiry"),
			BeforePlain - HP(First)));
	}

	return true;
}

#endif
