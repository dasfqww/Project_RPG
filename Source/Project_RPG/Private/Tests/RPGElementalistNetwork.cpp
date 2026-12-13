#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Ability/Player/RPGFireBoltAbility.h"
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
		bool bReady = false;
		bool bDone = false;
		bool bPressed = false;
		bool bReleased = false;
		TArray<TWeakObjectPtr<ARPGPlayer>> Mages;
		TArray<TWeakObjectPtr<ARPGSkillDamageSecurityTestPawn>> Targets;
		float HP[2]{};
		struct FFlight
		{
			bool bMontage = false;
			TSet<FObjectKey> Bolts;
			int32 Samples = 0;
			double FirstDistance = 0.;
			FVector Start = FVector::ZeroVector;
			double Distance = 0.;
		};
		FFlight Flights[2];

		void Write(const FString& Name, const FString& Data = TEXT("ok")) const
		{
			FFileHelper::SaveStringToFile(Data, *(Dir / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		bool Has(const FString& Name) const { return FPaths::FileExists(Dir / Name); }
		void Finish(const FString& Result)
		{
			Write(Role + TEXT(".result"), FString::Printf(TEXT("%s Iris %s"), *Result, *Evidence));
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
			const double Now = FPlatformTime::Seconds();
			MaxTickGap = FMath::Max(MaxTickGap, Now - PreviousTick);
			PreviousTick = Now;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				auto& Flight = Flights[Index];
				const auto* Anim = Mages[Index]->GetMesh()->GetAnimInstance();
				const auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
				Flight.bMontage |= Montage && Montage->GetFName() == TEXT("AM_FireBolt");
				for (TActorIterator<ARPGFireBoltProjectile> It(&World); It; ++It)
				{
					if (It->GetInstigator() != Mages[Index].Get() || It->IsHidden() || !It->HasActorBegunPlay()) continue;
					if (!It->GetIsReplicated() || !It->IsReplicatingMovement() || It->HasAuthority() != bServer
						|| It->GetActorEnableCollision() != bServer) return false;
					if (Flight.Samples++ == 0)
					{
						Flight.Start = It->GetActorLocation();
						Flight.FirstDistance = FVector::Dist2D(Flight.Start, Mages[Index]->GetActorLocation());
					}
					Flight.Bolts.Add(FObjectKey(*It));
					Flight.Distance = FMath::Max(Flight.Distance, FVector::Dist2D(Flight.Start, It->GetActorLocation()));
				}
			}
			return true;
		}

		void Verify(bool bServer)
		{
			bool bPass = true;
			Evidence += FString::Printf(TEXT(" maxTickMs=%.1f"), MaxTickGap * 1000.);
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const auto& Flight = Flights[Index];
				Evidence += FString::Printf(TEXT(" %s[%d] montage=%d bolts=%d samples=%d first=%.1f travel=%.1f"),
					Mages[Index]->IsLocallyControlled() ? TEXT("local") : TEXT("remote"), Index,
					Flight.bMontage, Flight.Bolts.Num(), Flight.Samples, Flight.FirstDistance, Flight.Distance);
				bPass &= Flight.bMontage && Flight.Bolts.Num() == 1 && Flight.Distance > 120.;
				if (bServer)
				{
					if (!Targets[Index].IsValid()) return Finish(TEXT("FAIL lost target"));
					const float Damage = HP[Index] - Targets[Index]->Attributes()->GetCurrentHealth();
					Evidence += FString::Printf(TEXT(" damage=%.1f"), Damage);
					bPass &= Damage == 25.f && !Mages[Index]->GetRPGAbilitySystemComponent()->GetAnimatingAbility();
				}
			}
			Finish(bPass ? TEXT("PASS") : TEXT("FAIL result"));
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
					HP[Targets.Num()] = Target->Attributes()->GetCurrentHealth();
					Targets.Add(Target);
				}
			}
			if (!bPressed)
			{
				// Equipment reconciliation finishes before the soft weapon class streams in.
				for (const auto& Mage : Mages)
					if (!Mage->GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(URPGFireBoltAbility::StaticClass()))
					{
						Waiting(TEXT("asynchronous weapon grant"));
						return;
					}
				if (!Has(TEXT("one.ready")) || !Has(TEXT("two.ready")) || !ReadyToSample()) return;
				if (!Start) Start = World.GetTimeSeconds();
				if (World.GetTimeSeconds() - Start < 1.) return;
				Start = World.GetTimeSeconds();
				bPressed = true;
				Write(TEXT("go"));
			}
			if (!Observe(World, true)) return Finish(TEXT("FAIL server projectile authority or collision"));
			if (World.GetTimeSeconds() - Start >= 4.) Verify(true);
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
			return IMC->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Key == EKeys::LeftMouseButton && Mapping.Action && Mapping.Action->GetFName() == TEXT("IA_LightAttack_Weapon")
					&& Input->QueryKeysMappedToAction(Mapping.Action.Get()).Contains(Mapping.Key);
			}) || Waiting(TEXT("left mouse mapping"));
		}

		void Client(UWorld& World)
		{
			auto* PC = World.GetFirstPlayerController();
			auto* Local = PC ? Cast<ARPGPlayer>(PC->GetPawn()) : nullptr;
			if (!Local || !PC->IsLocalController() || !CollectPlayers(World)) return;
			if (!bReady)
			{
				if (!ResolveInput(*Local, *PC) || !ReadyToSample()) return;
				Write(Role + TEXT(".ready"));
				bReady = true;
			}
			auto Send = [PC](EInputEvent Event)
			{
				PC->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
					EKeys::LeftMouseButton, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
			};
			if (!bPressed)
			{
				if (!Has(TEXT("go"))) return;
				Start = World.GetTimeSeconds();
				PreviousTick = FPlatformTime::Seconds();
				Send(IE_Pressed);
				bPressed = true;
			}
			if (!bReleased && World.GetTimeSeconds() - Start >= .16)
			{
				Send(IE_Released);
				bReleased = true;
				Evidence += TEXT("LeftMouseButton pressed/released");
			}
			if (!Observe(World, false)) return Finish(TEXT("FAIL client projectile authority or collision"));
			if (bReleased && Has(TEXT("server.result"))) Verify(false);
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
