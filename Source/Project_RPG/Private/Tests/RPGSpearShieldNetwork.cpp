#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGSpearThrustAbility.h"
#include "Animation/AnimMontage.h"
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
#include "Item/Weapon/RPGSpearShieldWeapon.h"
#include "Manager/DataManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Player/RPGPlayerState.h"
#include "Tests/RPGSpearShieldCombatFixture.h"

namespace RPGSpearShieldNetwork
{
	enum class EAction : uint8 { Attack, Hold, Advance, Jump, Roll, AutoStow };

	struct FStep
	{
		const TCHAR* Action;
		const TCHAR* Montage;
		float Damage;
		bool bIntercept;
		EAction ActionType = EAction::Attack;
	};

	static constexpr FStep Steps[] = {
		{TEXT("IA_SpearGuard"), TEXT("AM_SpearShieldGuard"), 0.f, true, EAction::Hold},
		{TEXT("IA_LightAttack_Weapon"), TEXT("AM_SpearShieldBasicThrust"), 20.f, false},
		{TEXT("IA_SpearCounter"), TEXT("AM_SpearShieldCounter"), 60.f, true},
		{TEXT("IA_SpearFlurry"), TEXT("AM_SpearShieldFlurry"), 40.f, false},
		{TEXT("IA_SpearBarrier"), TEXT("AM_SpearShieldBarrier"), 0.f, true},
		{TEXT("IA_SpearAdvance"), TEXT("AM_SpearShieldAdvance"), 40.f, false, EAction::Advance},
		{TEXT("IA_BowJump"), TEXT("Jump"), 0.f, false, EAction::Jump},
		{TEXT("IA_Roll"), TEXT("AM_SpearShieldRoll"), 0.f, false, EAction::Roll},
		{TEXT("Idle"), TEXT("AM_SpearShieldStow"), 0.f, false, EAction::AutoStow}
	};

	// Server fixture uses the production item registry, reconciliation and weapon
	// grants. Both clients only press/release keys through their real controller.
	static bool Equip(ARPGPlayer& Player)
	{
		auto* Definition = LoadObject<URPGItemDefinition>(nullptr,
			TEXT("/Game/Blueprints/GameData/Item/Weapons/DA_Item_TrainingSpearShield.DA_Item_TrainingSpearShield"));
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
			UE_LOG(LogTemp, Error, TEXT("Spear network equipment failed %s"), *Error);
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
		int32 Step = -1;
		bool bReady = false;
		bool bDone = false;
		bool bMoving = false;
		bool bRollPressed = false;
		FKey Held;
		TArray<FKey> Keys;
		TArray<TWeakObjectPtr<ARPGPlayer>> Knights;
		TArray<TWeakObjectPtr<ARPGSkillDamageSecurityTestPawn>> Targets;
		FVector Initial[2];
		float HP[2]{};
		bool Seen[2]{};
		double Peak[2]{};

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
			if (Reason != WaitingFor)
			{
				WaitingFor = Reason;
				UE_LOG(LogTemp, Display, TEXT("Spear network %s waiting for %s"), *Role, *Reason);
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
			if (Knights.Num() == 2) return Knights[0].IsValid() && Knights[1].IsValid();
			Knights.Reset();
			for (TActorIterator<ARPGPlayer> It(&World); It; ++It)
				if (It->GetPlayerState() && It->GetMesh()->GetAnimInstance() && It->GetRPGAttributeSet()->GetCurrentHealth() > 0.f)
					Knights.Add(*It);
			return Knights.Num() == 2 || Waiting(FString::Printf(TEXT("players (%d/2)"), Knights.Num()));
		}

		bool Observe(bool bServer)
		{
			for (int32 i = 0; i != 2; ++i)
			{
				auto* Player = Knights[i].Get();
				if (!Player || !Player->GetMesh()->GetAnimInstance()) return false;
				if (Steps[Step].ActionType == EAction::Jump)
				{
					Peak[i] = FMath::Max(Peak[i], Player->GetActorLocation().Z - Initial[i].Z);
					Seen[i] |= Player->GetCharacterMovement()->IsFalling() && Peak[i] > 12.;
					continue;
				}
				const auto* Montage = Player->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage();
				if (Seen[i] || !Montage || Montage->GetFName() != FName(Steps[Step].Montage)) continue;
				Seen[i] = true;
				UE_LOG(LogTemp, Display, TEXT("Spear network %s actor=%d montage=%s"), *Role, i, Steps[Step].Montage);
				if (bServer && Steps[Step].bIntercept)
				{
					if (!Targets[i].IsValid() || RPGSpearShieldTest::DispatchContact(*Targets[i], *Player) != 0) return false;
				}
			}
			return true;
		}

		void Server(UWorld& World)
		{
			if (!bReady) return Setup(World);
			if (!CollectPlayers(World)) return;
			if (Targets.IsEmpty())
			{
				for (auto& Knight : Knights)
					if (!Knight->GetCharacterMovement()->IsMovingOnGround()) return;
				for (auto& Knight : Knights)
				{
					if (!Equip(*Knight.Get())) return Finish(TEXT("FAIL equip"));
					Targets.Add(RPGSpearShieldTest::SpawnEnemy(*Knight.Get()));
					if (!Targets.Last().IsValid()) return Finish(TEXT("FAIL target"));
				}
			}
			// Reconcile can complete before its soft actor class has streamed in.
			// Wait for the loadout's grant, then for both replicated client mappings.
			if (Step < 0)
			{
				for (const auto& Knight : Knights)
					if (!Knight->GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(URPGSpearThrustAbility::StaticClass()))
					{
						Waiting(TEXT("asynchronous weapon grant"));
						return;
					}
				if (!Has(TEXT("one.ready")) || !Has(TEXT("two.ready"))) return;
				if (!Start) Start = World.GetTimeSeconds();
				if (World.GetTimeSeconds() - Start < 1.) return;
			}
			if (Step >= 0)
			{
				if (!Observe(true)) return Finish(TEXT("FAIL interception"));
				const auto Type = Steps[Step].ActionType;
				if (World.GetTimeSeconds() - Start < (Type == EAction::AutoStow ? 6.0 : 3.0)) return;
				for (int32 i = 0; i != 2; ++i)
				{
					if (!Targets[i].IsValid() || !Knights[i].IsValid()) return Finish(TEXT("FAIL missing participant"));
					const float Damage = HP[i] - Targets[i]->Attributes()->GetCurrentHealth();
					const double Travel = FVector::Dist2D(Initial[i], Knights[i]->GetActorLocation());
					Evidence += FString::Printf(TEXT(" %s[%d] seen=%d damage=%.0f travel=%.1f"), Steps[Step].Montage, i, Seen[i], Damage, Travel);
					if (Type == EAction::Jump) Evidence += FString::Printf(TEXT(" peak=%.1f"), Peak[i]);
					const auto* Loadout = Knights[i]->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
					if (!Seen[i] || Damage != Steps[Step].Damage || (Type == EAction::Advance && Travel < 150.)
						|| (Type == EAction::Jump && !Knights[i]->GetCharacterMovement()->IsMovingOnGround())
						|| (Type == EAction::Roll && Travel < 100.)
						|| (Type == EAction::AutoStow && (!Loadout || Loadout->GetCarryState() != ERPGWeaponCarryState::Stowed))
						|| Knights[i]->GetRPGAbilitySystemComponent()->GetAnimatingAbility()) return Finish(TEXT("FAIL server result"));
				}
			}
			if (++Step == UE_ARRAY_COUNT(Steps)) return Finish(TEXT("PASS"));
			for (int32 i = 0; i != 2; ++i)
			{
				Seen[i] = false;
				Initial[i] = Knights[i]->GetActorLocation();
				HP[i] = Targets[i]->Attributes()->GetCurrentHealth();
				const double Distance = Steps[Step].ActionType == EAction::Advance ? 265. : 115.;
				Targets[i]->SetActorLocation(Initial[i] + Knights[i]->GetActorForwardVector() * Distance);
			}
			Write(FString::Printf(TEXT("go%d"), Step));
			Start = World.GetTimeSeconds();
		}

		bool ResolveKeys(ARPGPlayer& Player, APlayerController& PC)
		{
			auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC.GetLocalPlayer());
			const auto* Loadout = Player.FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
			const auto* Weapon = Loadout ? Cast<ARPGSpearShieldWeapon>(Loadout->GetPresentationWeapon()) : nullptr;
			const auto* IMC = Weapon ? Weapon->PlayerWeaponData.WeaponInputMappingContext.Get() : nullptr;
			if (!Input || !IMC) return Waiting(TEXT("equipped input context"));
			if (!Player.GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(URPGSpearThrustAbility::StaticClass()))
				return Waiting(TEXT("weapon ability replication"));
			Keys.Reset();
			for (const auto& Entry : Steps)
			{
				if (Entry.ActionType == EAction::AutoStow)
				{
					Keys.Add(FKey());
					continue;
				}
				if (Entry.ActionType == EAction::Roll)
				{
					Keys.Add(EKeys::SpaceBar);
					continue;
				}
				const auto* Mapping = IMC->GetMappings().FindByPredicate([&](const FEnhancedActionKeyMapping& M)
				{
					return M.Action && M.Action->GetFName() == FName(Entry.Action) && !M.Key.IsGamepadKey()
						&& Input->QueryKeysMappedToAction(M.Action.Get()).Contains(M.Key);
				});
				if (!Mapping) return Waiting(Entry.Action);
				Keys.Add(Mapping->Key);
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
				if (!ResolveKeys(*Local, *PC)) return;
				Write(Role + TEXT(".ready"));
				bReady = true;
			}
			auto Send = [PC](const FKey& Key, EInputEvent Event)
			{
				UE_LOG(LogTemp, Display, TEXT("Spear network key=%s down=%d"), *Key.ToString(), Event == IE_Pressed);
				PC->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
					Key, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
			};
			if (Step >= 0)
			{
				if (!Observe(false)) return Finish(TEXT("FAIL missing player"));
				const double Elapsed = World.GetTimeSeconds() - Start;
				const auto Type = Steps[Step].ActionType;
				if (bMoving && !bRollPressed && Elapsed >= .22)
				{
					Held = Keys[Step];
					Send(Held, IE_Pressed);
					bRollPressed = true;
				}
				const double Release = Type == EAction::Hold ? 1.1 : Type == EAction::Roll ? .55 : .16;
				if (Held.IsValid() && Elapsed >= Release)
				{
					Send(Held, IE_Released);
					Held = FKey();
					if (bMoving)
					{
						Send(EKeys::W, IE_Released);
						bMoving = false;
					}
				}
			}
			const bool bFinal = Step + 1 == UE_ARRAY_COUNT(Steps);
			if (!Has(bFinal ? FString(TEXT("server.result")) : FString::Printf(TEXT("go%d"), Step + 1))) return;
			if (Step >= 0)
			{
				Evidence += FString::Printf(TEXT(" %s=%s seen=%d/%d"), Steps[Step].Montage, *Keys[Step].ToString(), Seen[0], Seen[1]);
				if (Steps[Step].ActionType == EAction::Jump)
					Evidence += FString::Printf(TEXT(" peak=%.1f/%.1f"), Peak[0], Peak[1]);
				if (!Seen[0] || !Seen[1] || Held.IsValid()) return Finish(TEXT("FAIL local/remote montage or key release"));
			}
			if (bFinal) return Finish(TEXT("PASS"));
			Seen[0] = Seen[1] = false;
			++Step;
			for (int32 i = 0; i != 2; ++i) Initial[i] = Knights[i]->GetActorLocation();
			if (Steps[Step].ActionType == EAction::Roll)
			{
				Send(EKeys::W, IE_Pressed);
				bMoving = true;
				Evidence += TEXT(" W+");
			}
			else if (Steps[Step].ActionType != EAction::AutoStow)
			{
				Held = Keys[Step];
				Send(Held, IE_Pressed);
			}
			Start = World.GetTimeSeconds();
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
		if (!FParse::Value(FCommandLine::Get(), TEXT("RPGSpearProof="), Probe->Dir) || Probe->Dir.IsEmpty()
			|| !FParse::Value(FCommandLine::Get(), TEXT("RPGSpearRole="), Probe->Role)
			|| !(Probe->Role == TEXT("server") || Probe->Role == TEXT("one") || Probe->Role == TEXT("two"))) return;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float Delta) { return Probe->Tick(Delta); }));
	});
}

#endif
