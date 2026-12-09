#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Skill/RPGBowSnareTrapAbility.h"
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
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Item/RPGBowSnareTrap.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGBowSnareTrapLifecycle,
	"ProjectRPG.Combat.Bow.SnareTrapLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGBowSnareTrapLifecycle::RunTest(const FString&)
{
	const TCHAR* SnarePackage = TEXT("/Game/LocalRPGAnimations/Bow/Skills/SnareTrap/DA_Skill_BowSnareTrap");
	if (!FPackageName::DoesPackageExist(SnarePackage))
	{
		AddInfo(TEXT("Optional licensed snare graph absent; no class grant is installed."));
		TestNull(TEXT("Native unbound snare class cannot supply a skill definition"),
			GetDefault<URPGBowSnareTrapAbility>()->GetSkillDefinition());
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
	if (!TestTrue(TEXT("Fourth independent Bow skill"), Class && Class->Skills.Num() >= 4
		&& Class->AllowedWeaponTypes.Num() == 1 && Class->AllowedWeaponTypes[0] == ERPGGladiatorWeaponType::Bow
		&& Class->DefaultSkillSlots.IsEmpty())) return false;
	const auto* Skill = Class->Skills[3].Definition.Get();
	const auto AbilityClass = Class->Skills[3].AbilityClass;
	if (!TestTrue(TEXT("In-place upper-body class skill definition"), Skill && Skill->SkillMontage
		&& !Skill->SkillMontage->HasRootMotion() && Skill->SkillMontage->IsValidSlot(TEXT("UpperBodySlot"))
		&& !Skill->SkillMontage->IsValidSlot(TEXT("FullBodySlot")) && AbilityClass
		&& AbilityClass->IsChildOf(URPGBowSnareTrapAbility::StaticClass()))) return false;
	TestTrue(TEXT("Snare is not a weapon grant"),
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
	Snapshot.DefinitionId = FPrimaryAssetId(TEXT("RPGItemDefinition"), TEXT("BowSnareFixture"));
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
	TSet<TWeakObjectPtr<ARPGBowSnareTrap>> Seen;
	auto Tick = [&](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Frame = FMath::Max(Frame, GFrameCounter) + 1;
			TGuardValue<uint64> Guard(GFrameCounter, Frame);
			World->Tick(LEVELTICK_All, 1.f/60.f);
			for (TActorIterator<ARPGBowSnareTrap> It(World); It; ++It)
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
	auto* Instance = Cast<URPGBowSnareTrapAbility>(Spec->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Skill instance"), Instance)) return false;
	TestTrue(TEXT("Source is the Pawn class owner, not the weapon"), Spec->SourceObject.Get() == Player);
	TestFalse(TEXT("Acquired but unslotted cannot activate"), ASC->TryActivateAbility(Handle));
	if (!TestTrue(TEXT("Restore four explicit combat slots"), Slots->InitializeSkillSlotsFromRecord(Generation, Profile->SkillSlots, Error))) return false;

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
	auto* Target = SpawnTarget(500,0,1);
	auto* Ally = SpawnTarget(90,0,0);
	if (!Target || !Ally) return false;
	auto* Control = NewObject<URPGCombatControlComponent>(Target);
	Target->AddInstanceComponent(Control);
	Control->RegisterComponent();
	Control->InitializeWithAbilitySystem(*Target->GetAbilitySystemComponent());
	auto HP = [&]() { return Target->Attributes()->GetCurrentHealth(); };
	auto Press = [&]() { Slots->BeginUseSkillSlot(3); Slots->EndUseSkillSlot(3); };
	auto WaitCooldown = [&]() { Tick(FMath::CeilToInt((Skill->BaseCooldown + 1.f) * 60.f)); };
	const int32 CastTicks = FMath::CeilToInt(Skill->SkillMontage->GetPlayLength() * 60.f) + 8;
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	TestFalse(TEXT("Active Bow required"), ASC->TryActivateAbility(Handle));
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	Press();
	if (!TestTrue(TEXT("Fourth slot begins placement"), Instance->IsActive())) return false;
	Press();
	Tick(CastTicks);
	TestFalse(TEXT("Caster free after placement montage"), Instance->IsActive());
	TestEqual(TEXT("Exactly one rune"), Seen.Num(), 1);
	TestEqual(TEXT("Friendly pawn leaves rune armed"), Ally->Attributes()->GetCurrentHealth(), 1000.f);
	TestEqual(TEXT("Distant hostile unharmed"), HP(), 1000.f);
	auto MoveIn = [&]() { Target->SetActorLocation(Start + FVector(95,0,0)); Tick(12); };
	MoveIn();
	TestEqual(TEXT("Delayed entry deals one approved hit"), HP(), 988.f);
	TestTrue(TEXT("Receiver owns root after approved damage"), RPGAdditionalDebuff::IsRooted(Target));
	Tick(140);
	TestFalse(TEXT("Root expires"), RPGAdditionalDebuff::IsRooted(Target));
	TestEqual(TEXT("Single use"), HP(), 988.f);
	Press();
	TestFalse(TEXT("Cooldown blocks replacement"), Instance->IsActive());

	WaitCooldown();
	Seen.Reset(); Press(); ASC->CancelAbilityHandle(Handle); Tick(CastTicks);
	TestEqual(TEXT("Pre-placement cancel gives no rune"), Seen.Num(), 0);
	TestEqual(TEXT("Pre-placement cancel gives no damage"), HP(), 988.f);

	WaitCooldown();
	Target->SetActorLocation(Start + FVector(500,0,0));
	Press(); Tick(CastTicks);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Secondary);
	MoveIn();
	TestEqual(TEXT("Equipment revocation disarms a deployed rune"), HP(), 988.f);
	Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
	WaitCooldown();
	Target->GetAbilitySystemComponent()->AddLooseGameplayTag(RPGAdditionalDebuff::ImmunityTag(ERPGCombatEffectKind::Root));
	Press(); Tick(CastTicks + 36);
	TestEqual(TEXT("Root immunity preserves approved damage"), HP(), 976.f);
	TestFalse(TEXT("Root immunity honored"), RPGAdditionalDebuff::IsRooted(Target));
	Target->GetAbilitySystemComponent()->RemoveLooseGameplayTag(RPGAdditionalDebuff::ImmunityTag(ERPGCombatEffectKind::Root));

	WaitCooldown();
	Target->SetActorLocation(Start + FVector(500,0,0));
	Press(); Tick(CastTicks + 370); MoveIn();
	TestEqual(TEXT("Expired rune cannot trigger"), HP(), 976.f);
	AddInfo(FString::Printf(TEXT("Snare: delayed HP 1000->988; immune HP 988->%.0f; expiry/ally/cancel/revoke checked"), HP()));
	return true;
}
#endif
