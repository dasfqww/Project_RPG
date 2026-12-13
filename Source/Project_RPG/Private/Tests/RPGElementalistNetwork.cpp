#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGFireBoltAbility.h"
#include "AnimInstance/Player/RPGPlayerLinkedAnimLayer.h"
#include "Animation/AnimMontage.h"
#include "Animation/BlendSpace.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Component/Equipment/RPGAuthoritativeEquipmentComponent.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Controller/RPGPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Item/Definition/RPGItemDefinition.h"
#include "Item/RPGElementSpell.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Item/RPGFireBoltProjectile.h"
#include "UObject/ObjectKey.h"
#include "Manager/DataManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Player/RPGPlayerState.h"
#include "Tests/RPGElementalistFixture.h"

namespace RPGElementalistNetwork
{
	enum class EKind : uint8 { Bolt, Spell, Jump, Roll, Stow, Draw, Strafe };

	struct FStep
	{
		EKind Kind;
		const TCHAR* Name;
		const TCHAR* Input;
		FKey Key;
		float Seconds;
		float Damage;
		double Range;
		ERPGElementSpell Spell = ERPGElementSpell::FrostWave;
	};

	// Two elements arm a single explosion. The third spell deals its four
	// ground ticks plus one burst. Ice Spear must not consume it again.
	static const FStep Steps[] = {
		{EKind::Bolt, TEXT("AM_FireBolt"), TEXT("IA_LightAttack_Weapon"), EKeys::LeftMouseButton, 4.f, 25.f, 1150.},
		{EKind::Spell, TEXT("AM_FrostWave"), TEXT("IA_FrostWave"), EKeys::RightMouseButton, 3.f, 15.f, 250.},
		{EKind::Spell, TEXT("AM_FireZone"), TEXT("IA_FireZone"), EKeys::X, 5.5f, 60.f, 600., ERPGElementSpell::FireZone},
		{EKind::Spell, TEXT("AM_IceSpear"), TEXT("IA_IceSpear"), EKeys::LeftShift, 3.f, 50.f, 1000., ERPGElementSpell::IceSpear},
		{EKind::Jump, TEXT("Jump"), TEXT("IA_BowJump"), EKeys::LeftAlt, 3.f, 0.f, 1000.},
		{EKind::Roll, TEXT("AM_ElementalistRoll"), nullptr, EKeys::SpaceBar, 3.f, 0.f, 1000.},
		{EKind::Stow, TEXT("AM_ElementalistStow"), nullptr, FKey(), 5.f, 0.f, 600.},
		{EKind::Draw, TEXT("AM_ElementalistDraw"), TEXT("IA_TargetLock"), EKeys::LeftControl, 2.5f, 0.f, 600.},
		{EKind::Strafe, TEXT("Strafe"), nullptr, EKeys::D, 2.f, 0.f, 600.},
	};

	// Server fixture uses the production item registry, reconciliation and weapon
	// grants. Both clients only press/release keys through their real controller.
	static bool Equip(ARPGPlayer& Player)
	{
		auto* Definition = LoadObject<URPGItemDefinition>(nullptr,
			TEXT("/Game/Blueprints/GameData/Item/Weapons/DA_Item_TrainingStaff.DA_Item_TrainingStaff"));
		auto* Equipment = Player.FindComponentByClass<URPGAuthoritativeEquipmentComponent>();
		auto* Data = Player.GetGameInstance()->GetSubsystem<UDataManager>();
		auto* ASC = Player.GetRPGAbilitySystemComponent();
		if (!Definition || !Equipment || !Data || !ASC) return false;
		const FRPGItemOwnerRef Owner{ERPGItemOwnerType::Character, FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower)};
		const FRPGItemLocation Slot{ERPGItemContainerType::Equipment, Owner.OwnerId, static_cast<int32>(EEquipmentSlotType::Weapon_Primary_R)};
		FRPGItemInstanceState State;
		FRPGItemRecord Record;
		FString Error;
		if (!FRPGItemInstanceState::TryRestore(FGuid::NewGuid(), 19, 1, {}, {}, State)
			|| !FRPGItemRecord::TryRestore(Definition->GetPrimaryAssetId(), Definition->GetDefinitionVersion(), Owner, Slot, State, 1,
				ERPGItemLifecycleState::Active, {}, Record) || !Equipment->Reconcile(Owner, { Record }, *Data, &Error))
		{
			UE_LOG(LogTemp, Error, TEXT("Elementalist network equipment failed %s"), *Error);
			return false;
		}
		Equipment->SetActiveEquipState(EEquipState::WeaponSet_Primary);
		RPGSpearShieldTest::SetStamina(*ASC, 100.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackSpeedAttribute(), 1.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 1.f);
		ASC->SetNumericAttributeBase(URPGAttributeSet::GetCriticalChanceAttribute(), 0.f);
		Player.ForceNetUpdate();
		return true;
	}

	struct FProbe
	{
		FString Dir, Role, Evidence;
		FString WaitingFor;
		double Start = 0.;
		double PreviousTick = 0.;
		double MaxTickGap = 0.;
		int32 StableFrames = 0;
		int32 Step = -1;
		TStrongObjectPtr<UBlendSpace> Fallback;
		bool bReady = false;
		bool bDone = false;
		bool bPressed = false;
		bool bReleased = false;
		TArray<TWeakObjectPtr<ARPGPlayer>> Mages;
		TArray<TWeakObjectPtr<ARPGSkillDamageSecurityTestPawn>> Targets;
		float HP[2]{};
		struct FObservation
		{
			bool bSeen = false;
			FVector Initial = FVector::ZeroVector;
			double Peak = 0.;
			FString Strafe;
			TSet<FObjectKey> Bolts;
			TSet<FObjectKey> Spells;
			TSet<FObjectKey> Bursts;
			int32 Samples = 0;
			double FirstDistance = 0.;
			FVector Start = FVector::ZeroVector;
			double Distance = 0.;
		};
		FObservation Observations[2];

		void Write(const FString& Name, const FString& Data = TEXT("ok")) const
		{
			FFileHelper::SaveStringToFile(Data, *(Dir / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		bool Has(const FString& Name) const { return FPaths::FileExists(Dir / Name); }
		void Finish(const FString& Result)
		{
			Write(Role + TEXT(".result"), FString::Printf(TEXT("%s Iris step=%d %s"), *Result, Step, *Evidence));
			bDone = true;
		}
		bool Waiting(const FString& Reason)
		{
			StableFrames = 0;
			if (Reason != WaitingFor)
			{
				WaitingFor = Reason;
				UE_LOG(LogTemp, Display, TEXT("Elementalist network %s waiting for %s"), *Role, *Reason);
			}
			return false;
		}
		void Setup(UWorld& World)
		{
			auto* Mode = World.GetAuthGameMode();
			if (!Mode) return;
			if (World.GetMapName() != TEXT("Entry") || Mode->GetClass() != AGameModeBase::StaticClass())
				return Finish(TEXT("FAIL expected test world"));
			Mode->DefaultPawnClass = LoadClass<APawn>(nullptr, TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
			Mode->PlayerControllerClass = LoadClass<ARPGPlayerController>(nullptr, TEXT("/Game/Blueprints/Controller/BP_PlayerController.BP_PlayerController_C"));
			Mode->PlayerStateClass = ARPGPlayerState::StaticClass();
			if (!Mode->DefaultPawnClass || !Mode->PlayerControllerClass) return Finish(TEXT("FAIL player classes"));
			auto* Floor = World.SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			Floor->SetActorScale3D(FVector(60, 60, 1));
			Floor->SetReplicates(true);
			Floor->SetReplicateMovement(true);
			Floor->GetStaticMeshComponent()->SetIsReplicated(true);
			Floor->bAlwaysRelevant = true;
			for (float Y : {-650.f, 650.f}) World.SpawnActor<APlayerStart>(FVector(0, Y, 150), FRotator::ZeroRotator);
			Write(TEXT("server.ready"));
			bReady = true;
		}

		bool CollectPlayers(UWorld& World)
		{
			if (Mages.Num() == 2) return Mages[0].IsValid() && Mages[1].IsValid();
			Mages.Reset();
			for (TActorIterator<ARPGPlayer> It(&World); It; ++It)
				if (It->GetPlayerState() && It->GetMesh()->GetAnimInstance() && It->GetRPGAttributeSet()->GetCurrentHealth() > 0.f)
					Mages.Add(*It);
			return Mages.Num() == 2 || Waiting(FString::Printf(TEXT("players (%d/2)"), Mages.Num()));
		}

		// Connecting or streaming the two pawn presentations can stall the game
		// thread. Wait for normal frames before the first click, without loading
		// a montage, spawning a bolt or priming the ability from the test.
		bool ReadyToSample()
		{
			for (const auto& Mage : Mages)
			{
				const auto* Loadout = Mage->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
				const auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
				if (!IsValid(Weapon) || Weapon->GetWeaponType() != ERPGGladiatorWeaponType::Staff)
					return Waiting(TEXT("both staff presentations"));
			}
			const double Now = FPlatformTime::Seconds();
			StableFrames = Now - PreviousTick <= .1 ? StableFrames + 1 : 0;
			PreviousTick = Now;
			return StableFrames >= 20;
		}

		bool Observe(UWorld& World, bool bServer)
		{
			const auto& Action = Steps[Step];
			const double Now = FPlatformTime::Seconds();
			MaxTickGap = FMath::Max(MaxTickGap, Now - PreviousTick);
			PreviousTick = Now;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				auto* Mage = Mages[Index].Get();
				if (!Mage || !Mage->GetMesh()->GetAnimInstance()) return false;
				auto& State = Observations[Index];
				const auto* Montage = Mage->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage();
				if (Action.Kind == EKind::Jump)
				{
					State.Peak = FMath::Max(State.Peak, Mage->GetActorLocation().Z - State.Initial.Z);
					State.bSeen |= Mage->GetCharacterMovement()->IsFalling() && State.Peak > 12.;
				}
				else if (Action.Kind == EKind::Strafe)
				{
					if (State.bSeen || FVector::Dist2D(Mage->GetActorLocation(), State.Initial) < 30.) continue;
					// Lock-on is local. Other peers must still see the lateral movement.
					if (!Mage->IsLocallyControlled()) State.bSeen = true;
					else
					{
						const auto* PC = Cast<ARPGPlayerController>(Mage->GetController());
						const auto* Loadout = Mage->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
						const auto* Staff = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
						const auto* Layer = Staff ? Cast<URPGPlayerLinkedAnimLayer>(Mage->GetMesh()->GetLinkedAnimLayerInstanceByClass(
							Staff->PlayerWeaponData.WeaponAnimLayerToLink)) : nullptr;
						if (Mage->GetVelocity().Size2D() < 30.) continue;
						const auto* Target = PC ? PC->GetSkillLockedTarget() : nullptr;
						const auto* Enemy = Cast<ARPGNonPlayerCharacter>(Target);
						const int32 Team = Enemy ? Enemy->GetGenericTeamId().GetId() : INDEX_NONE;
						const bool bLock = Mage->GetRPGAbilitySystemComponent()->HasMatchingGameplayTag(
							FGameplayTag::RequestGameplayTag(TEXT("Player.Status.TargetLock")));
						const bool bGrid = Layer && Layer->ShouldUseArmedDirectionalLocomotion(Fallback.Get());
						const float Direction = Layer ? Layer->GetArmedLocomotionDirection() : 0.f;
						State.Strafe = FString::Printf(TEXT(" target=%s team=%d lock=%d grid=%d direction=%.1f speed=%.1f"),
							*GetNameSafe(Target), Team, bLock, bGrid, Direction, Mage->GetVelocity().Size2D());
						State.bSeen = Team == 1 && bLock && bGrid &&
							FMath::Abs(Direction - 90.f) < 30.f;
					}
				}
				else State.bSeen |= Montage && Montage->GetFName() == FName(Action.Name);
				if (Action.Kind == EKind::Spell)
				{
					for (TActorIterator<ARPGElementSpell> It(&World); It; ++It)
					{
						if (!It->HasActorBegunPlay() || It->GetInstigator() != Mage) continue;
						if (!It->GetIsReplicated() || It->HasAuthority() != bServer) return false;
						if (It->GetSpell() == Action.Spell) State.Spells.Add(FObjectKey(*It));
						if (It->GetSpell() == ERPGElementSpell::Fusion) State.Bursts.Add(FObjectKey(*It));
					}
				}
				if (Action.Kind != EKind::Bolt) continue;
				for (TActorIterator<ARPGFireBoltProjectile> It(&World); It; ++It)
				{
					if (It->GetInstigator() != Mage || It->IsHidden() || !It->HasActorBegunPlay()) continue;
					if (!It->GetIsReplicated() || !It->IsReplicatingMovement() || It->HasAuthority() != bServer
						|| It->GetActorEnableCollision() != bServer) return false;
					if (State.Samples++ == 0)
					{
						State.Start = It->GetActorLocation();
						State.FirstDistance = FVector::Dist2D(State.Start, Mage->GetActorLocation());
					}
					State.Bolts.Add(FObjectKey(*It));
					State.Distance = FMath::Max(State.Distance, FVector::Dist2D(State.Start, It->GetActorLocation()));
				}
			}
			return true;
		}

		bool Verify(bool bServer)
		{
			const auto& Action = Steps[Step];
			bool bPass = true;
			Evidence += FString::Printf(TEXT(" %s=%s maxTickMs=%.1f"), Action.Name, *Action.Key.ToString(), MaxTickGap * 1000.);
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const auto* Mage = Mages[Index].Get();
				const auto& State = Observations[Index];
				if (!Mage) return false;
				const double Travel = FVector::Dist2D(State.Initial, Mage->GetActorLocation());
				Evidence += FString::Printf(TEXT(" %s[%d] seen=%d"), Mage->IsLocallyControlled() ? TEXT("local") : TEXT("remote"),
					Index, State.bSeen);
				bPass &= State.bSeen;
				if (Action.Kind == EKind::Spell)
				{
					Evidence += FString::Printf(TEXT(" spells=%d fusion=%d"), State.Spells.Num(), State.Bursts.Num());
					bPass &= State.Spells.Num() == 1 && State.Bursts.Num() == (Action.Spell == ERPGElementSpell::FireZone ? 1 : 0);
				}
				if (Action.Kind == EKind::Bolt)
				{
					Evidence += FString::Printf(TEXT(" bolts=%d samples=%d first=%.1f travel=%.1f"),
						State.Bolts.Num(), State.Samples, State.FirstDistance, State.Distance);
					bPass &= State.Bolts.Num() == 1 && State.Distance > 120.;
				}
				if (Action.Kind == EKind::Jump)
				{
					Evidence += FString::Printf(TEXT(" peak=%.1f"), State.Peak);
					bPass &= Mage->GetCharacterMovement()->IsMovingOnGround();
				}
				if (Action.Kind == EKind::Roll || Action.Kind == EKind::Strafe)
				{
					Evidence += FString::Printf(TEXT(" travel=%.1f"), Travel);
					if (Action.Kind == EKind::Strafe && Mage->IsLocallyControlled())
						Evidence += State.Strafe;
					bPass &= Travel > (Action.Kind == EKind::Roll ? 100. : 30.);
				}
				if (Action.Kind == EKind::Draw || Action.Kind == EKind::Stow)
				{
					const auto* Loadout = Mage->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
					bPass &= Loadout && Loadout->GetCarryState() == (Action.Kind == EKind::Draw ?
						ERPGWeaponCarryState::Drawn : ERPGWeaponCarryState::Stowed);
				}
				if (bServer)
				{
					if (!Targets[Index].IsValid()) return false;
					const float Damage = HP[Index] - Targets[Index]->Attributes()->GetCurrentHealth();
					Evidence += FString::Printf(TEXT(" damage=%.1f"), Damage);
					bPass &= Damage == Action.Damage && !Mage->GetRPGAbilitySystemComponent()->GetAnimatingAbility();
				}
			}
			return bPass;
		}

		void BeginStep(UWorld& World)
		{
			++Step;
			Start = World.GetTimeSeconds();
			PreviousTick = FPlatformTime::Seconds();
			MaxTickGap = 0.;
			bPressed = false;
			bReleased = false;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				Observations[Index] = FObservation{};
				Observations[Index].Initial = Mages[Index]->GetActorLocation();
			}
		}

		void Server(UWorld& World)
		{
			if (!bReady) return Setup(World);
			if (!CollectPlayers(World)) return;
			if (Targets.IsEmpty())
			{
				for (auto& Mage : Mages)
					if (!Mage->GetCharacterMovement()->IsMovingOnGround()) return;
				for (auto& Mage : Mages)
				{
					if (!Equip(*Mage.Get())) return Finish(TEXT("FAIL equip"));
					auto* Target = RPGElementalistTest::SpawnTarget(*Mage.Get());
					if (!Target) return Finish(TEXT("FAIL target"));
					// These damage meters use a server-only AI controller for team identity.
					// Never offer a client a second, teamless lock candidate.
					Target->SetReplicates(false);
					Targets.Add(Target);
				}
			}
			if (Step < 0)
			{
				for (const auto& Mage : Mages)
					if (!Mage->GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()))
					{
						Waiting(TEXT("asynchronous weapon grant"));
						return;
					}
				if (!Has(TEXT("one.ready")) || !Has(TEXT("two.ready")) || !ReadyToSample()) return;
				if (!Start) Start = World.GetTimeSeconds();
				if (World.GetTimeSeconds() - Start < 1.) return;
			}
			else
			{
				if (!Observe(World, true)) return Finish(TEXT("FAIL server observation"));
				if (World.GetTimeSeconds() - Start < Steps[Step].Seconds) return;
				if (!Verify(true)) return Finish(TEXT("FAIL server result"));
				if (Step + 1 == UE_ARRAY_COUNT(Steps)) return Finish(TEXT("PASS"));
			}
			BeginStep(World);
			for (int32 Index = 0; Index < 2; ++Index)
			{
				HP[Index] = Targets[Index]->Attributes()->GetCurrentHealth();
				const FVector Location = Observations[Index].Initial + Mages[Index]->GetActorForwardVector() * Steps[Step].Range;
				if (Steps[Step].Kind == EKind::Stow)
				{
					// Use an actual NPC capsule and its replicated encounter team for the
					// lock-on phase. Allow replication to settle during the idle interval.
					Targets[Index]->SetActorEnableCollision(false);
					const FTransform Spawn(Location);
					auto* Enemy = World.SpawnActorDeferred<ARPGNonPlayerCharacter>(ARPGNonPlayerCharacter::StaticClass(),
						Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
					if (!Enemy) return Finish(TEXT("FAIL lock target"));
					// This stationary target has no NPC AI startup data.
					Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
					Enemy->ConfigureEncounterSummon(1);
					Enemy->bAlwaysRelevant = true;
					Enemy->FinishSpawning(Spawn);
					auto* ASC = Enemy->GetRPGAbilitySystemComponent();
					ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), 100.f);
					ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), 100.f);
					Enemy->ForceNetUpdate();
				}
				else Targets[Index]->SetActorLocation(Location);
			}
			Write(FString::Printf(TEXT("go%d"), Step));
		}

		bool ResolveInput(ARPGPlayer& Player, APlayerController& PC)
		{
			auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC.GetLocalPlayer());
			const auto* Loadout = Player.FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
			const auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
			const auto* IMC = Weapon ? Weapon->PlayerWeaponData.WeaponInputMappingContext.Get() : nullptr;
			if (!Input || !IMC || IMC->GetFName() != TEXT("IMC_Staff")) return Waiting(TEXT("staff input context"));
			if (!Player.GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()))
				return Waiting(TEXT("weapon ability replication"));
			for (const auto& Action : Steps)
			{
				if (!Action.Input) continue;
				if (!IMC->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Mapping)
				{
					return Mapping.Key == Action.Key && Mapping.Action && Mapping.Action->GetFName() == FName(Action.Input)
						&& Input->QueryKeysMappedToAction(Mapping.Action.Get()).Contains(Mapping.Key);
				})) return Waiting(Action.Input);
			}
			return true;
		}

		void Client(UWorld& World)
		{
			auto* PC = World.GetFirstPlayerController();
			auto* Local = PC ? Cast<ARPGPlayer>(PC->GetPawn()) : nullptr;
			if (!Local || !PC->IsLocalController() || !CollectPlayers(World)) return;
			if (!bReady)
			{
				if (!ResolveInput(*Local, *PC) || !ReadyToSample()) return;
				// NullRHI never renders the mesh. Evaluate its linked pose as a visible
				// client would, while keeping normal input, targeting and movement.
				Local->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				Fallback.Reset(LoadObject<UBlendSpace>(nullptr, TEXT("/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed.BS_Unarmed")));
				if (!Fallback.IsValid()) return Finish(TEXT("FAIL public gait"));
				Write(Role + TEXT(".ready"));
				bReady = true;
			}
			auto Send = [PC](const FKey& Key, EInputEvent Event)
			{
				UE_LOG(LogTemp, Display, TEXT("Elementalist network key=%s down=%d"), *Key.ToString(), Event == IE_Pressed);
				PC->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
					Key, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
			};
			if (Step >= 0)
			{
				const auto& Action = Steps[Step];
				const double Elapsed = World.GetTimeSeconds() - Start;
				const bool bRoll = Action.Kind == EKind::Roll;
				if (!bPressed && Elapsed >= (bRoll ? .22 : 0.))
				{
					if (Action.Key.IsValid()) Send(Action.Key, IE_Pressed);
					bPressed = true;
				}
				if (!bReleased && Elapsed >= (bRoll ? .55 : Action.Kind == EKind::Strafe ? 1. : .16))
				{
					if (Action.Key.IsValid()) Send(Action.Key, IE_Released);
					if (bRoll) Send(EKeys::W, IE_Released);
					bReleased = true;
				}
				if (!Observe(World, false)) return Finish(TEXT("FAIL client observation"));
			}
			const bool bFinal = Step + 1 == UE_ARRAY_COUNT(Steps);
			if (!Has(bFinal ? FString(TEXT("server.result")) : FString::Printf(TEXT("go%d"), Step + 1))) return;
			if (Step >= 0 && (!bReleased || !Verify(false))) return Finish(TEXT("FAIL local/remote result"));
			if (bFinal) return Finish(TEXT("PASS"));
			BeginStep(World);
			if (Steps[Step].Kind == EKind::Roll)
			{
				Send(EKeys::W, IE_Pressed);
				Evidence += TEXT(" W+");
			}
		}

		bool Tick(float)
		{
			if (Has(Role + TEXT(".exit")))
			{
				FPlatformMisc::RequestExitWithStatus(false, 0);
				return false;
			}
			if (bDone) return true;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				UWorld* World = Context.World();
				if (!World || Context.WorldType != EWorldType::Game || World->GetNetMode() == NM_Standalone) continue;
				auto* Driver = World->GetNetDriver();
				if (!Driver || !Driver->IsUsingIrisReplication()) continue;
				if (Role == TEXT("server") && World->GetNetMode() == NM_DedicatedServer) Server(*World);
				else if (Role != TEXT("server") && World->GetNetMode() == NM_Client) Client(*World);
				break;
			}
			return true;
		}
	};

	static const FDelegateHandle Registration = FCoreDelegates::GetOnPostEngineInit().AddLambda([]
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("RPGNetTestMode"))) return;
		auto Probe = MakeShared<FProbe>();
		if (!FParse::Value(FCommandLine::Get(), TEXT("RPGElementalistProof="), Probe->Dir) || Probe->Dir.IsEmpty()
			|| !FParse::Value(FCommandLine::Get(), TEXT("RPGElementalistRole="), Probe->Role)
			|| !(Probe->Role == TEXT("server") || Probe->Role == TEXT("one") || Probe->Role == TEXT("two"))) return;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float Delta) { return Probe->Tick(Delta); }));
	});
}

#endif
