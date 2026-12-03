#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "BrainComponent.h"
#include "Camera/CameraActor.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Combat/RPGJustGuardComponent.h"
#include "Component/Combat/PawnCombatComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/RPGSecurityValidationComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Controller/RPGPlayerController.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "Item/RPGProjectileBase.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Player/RPGPlayerState.h"
#include "RPGGameplayTags.h"
#include "Sound/AudioSettings.h"
#include "Sound/SoundSubmix.h"
#include "UnrealClient.h"

namespace RPGJustGuardNetwork
{
    // Dev-only natural Guardian overlap, two real owned clients, no synthetic damage or guard result.
    struct FProbe : public TSharedFromThis<FProbe>
    {
        FString Directory, Role;
        double Deadline = 0., Next = 0.;
        int32 Stage = 0, Phase = 0;
        uint32 PressedSerial = 0;
        double LateImpactTime = 0.;
        bool bLateInjected = false, bReportedNetConditions = false;
        TWeakObjectPtr<ARPGNonPlayerCharacter> Guardian;
        TMap<TWeakObjectPtr<ARPGPlayer>, int32> Confirmations;
        TArray<float> HPBefore;
        bool bAttackSeen = false, bOwnerControlSeen = false, bOwnerPoseSeen = false;
        uint32 CueCaptured = 0;
        int32 SuccessCaptured = 0;
        const bool bCastFeedback = FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardCastProof"));
        int32 Flights = 0;
        TWeakObjectPtr<ARPGProjectileBase> FirstFlight;
        TWeakObjectPtr<USoundSubmix> RecordedMix;
        float HP(ARPGPlayer* P) const { return P->GetRPGAbilitySystemComponent()->GetNumericAttribute(URPGAttributeSet::GetCurrentHealthAttribute()); }

        void Write(const FString& Name, const FString& Data) const
        {
            FFileHelper::SaveStringToFile(Data, *(Directory / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
        bool Fail(const TCHAR* Reason)
        {
            UE_LOG(LogTemp, Error, TEXT("JUST_GUARD_NETWORK_FAIL Role=%s Stage=%d Phase=%d %s"), *Role, Stage, Phase, Reason);
            Write(Role + TEXT(".result"), FString::Printf(TEXT("FAIL phase=%d %s"), Phase, Reason));
            FPlatformMisc::RequestExitWithStatus(false, 1);
            return false;
        }
        TArray<ARPGPlayer*> Players(UWorld* World)
        {
            TArray<ARPGPlayer*> Found;
            for (TActorIterator<ARPGPlayer> It(World); It; ++It)
                if (It->GetPlayerState() && It->GetMesh()->GetAnimInstance() && HP(*It) > 0.f) Found.Add(*It);
            Found.Sort([](const ARPGPlayer& A, const ARPGPlayer& B){ return A.GetPlayerState()->GetPlayerId() < B.GetPlayerState()->GetPlayerId(); });
            for (auto* Player : Found)
            {
                if (Confirmations.Contains(Player)) continue;
                Confirmations.Add(Player, 0);
                if (auto* Guard = Player->FindComponentByClass<URPGJustGuardComponent>())
                    Guard->OnGuardConfirmed.AddLambda([Weak = TWeakPtr<FProbe>(AsShared()), P = TWeakObjectPtr<ARPGPlayer>(Player)]
                    {
                        if (auto Self = Weak.Pin())
                        {
                            ++Self->Confirmations.FindOrAdd(P);
                            UE_LOG(LogTemp, Display, TEXT("JUST_GUARD_CONFIRMED Role=%s Player=%s Count=%d"),
                                *Self->Role, *GetNameSafe(P.Get()), Self->Confirmations[P]);
                        }
                    });
            }
            return Found;
        }

        bool Setup(UWorld* World)
        {
            auto* Mode = World->GetAuthGameMode();
            if (!Mode) return true;
            if (World->GetMapName() != TEXT("Entry") || Mode->GetClass() != AGameModeBase::StaticClass()) return Fail(TEXT("ExpectedEntry"));
            Mode->DefaultPawnClass = LoadClass<APawn>(nullptr, TEXT("/Game/Blueprints/Character/Player/BP_Player.BP_Player_C"));
            Mode->PlayerControllerClass = LoadClass<APlayerController>(nullptr, TEXT("/Game/Blueprints/Controller/BP_PlayerController.BP_PlayerController_C"));
            Mode->PlayerStateClass = ARPGPlayerState::StaticClass();
            if (!Mode->DefaultPawnClass || !Mode->PlayerControllerClass) return Fail(TEXT("MissingPlayerAssets"));
            FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0,0,-50), FRotator::ZeroRotator, Params);
            Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
            Floor->SetActorScale3D(FVector(40,40,1)); Floor->SetReplicates(true); Floor->SetReplicateMovement(true);
            Floor->GetStaticMeshComponent()->SetIsReplicated(true); Floor->bAlwaysRelevant = true;
            for (float X : {0.f, 700.f}) World->SpawnActor<APlayerStart>(FVector(X,0,150), FRotator::ZeroRotator, Params);
            Write(TEXT("server.ready"), TEXT("ready"));
            Stage = 1;
            return true;
        }

        bool TickCastFlights(double Now)
        {
            if (Now < Next) return true;
            if (Flights == 3)
            {
                Write(TEXT("server.result"), TEXT("PASS two melee warnings, first and reused flight, unblockable flight"));
                Stage = 99;
                return true;
            }

            auto* ASC = Guardian->GetRPGAbilitySystemComponent();
            if (Flights == 2) ASC->AddLooseGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
            auto* Class = LoadClass<ARPGProjectileBase>(nullptr,
                TEXT("/Game/Blueprints/Character/NPC/Gruntling/Glacer/BP_Projectile_Glacer.BP_Projectile_Glacer_C"));
            auto* Flight = ARPGProjectileBase::LaunchPooledProjectile(Class,
                Guardian->GetActorLocation() + FVector(0, 0, 300), FRotator::ZeroRotator, Guardian.Get(), {});
            if (Flights == 2) ASC->RemoveLooseGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
            if (!Flight || (Flights > 0 && Flight != FirstFlight.Get())) return Fail(TEXT("CastFlightPool"));
            FirstFlight = Flight;
            Flight->SetLifeSpan(1.2f);
            ++Flights;
            Next = Now + 2.;
            return true;
        }

        bool Tick(float)
        {
            UWorld* World = nullptr;
            if (GEngine) for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() != NM_Standalone)
                    { World = Context.World(); break; }
            if (!World) return true;
            const bool bServer = World->GetNetMode() == NM_DedicatedServer;
            if (Role.IsEmpty())
            {
                FParse::Value(FCommandLine::Get(), TEXT("RPGJustGuardProofDir="), Directory);
                Role = bServer ? TEXT("server") : FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardOwner")) ? TEXT("owner") : TEXT("observer");
                // The runner starts the two client processes sequentially.
                Deadline = FPlatformTime::Seconds() + 600.;
            }
            if (FPlatformTime::Seconds() > Deadline) return Fail(TEXT("Deadline"));
            if (Stage == 99)
            {
                if (FPaths::FileExists(Directory / TEXT("exit"))) { FPlatformMisc::RequestExitWithStatus(false, 0); return false; }
                return true;
            }
            auto* Driver = World->GetNetDriver();
            if (!Driver || !Driver->IsUsingIrisReplication()) return true;
            if (!bReportedNetConditions)
            {
                bReportedNetConditions = true;
                UE_LOG(LogTemp, Display, TEXT("GUARD_LATENCY_NET Role=%s LagMin=%d LagMax=%d Loss=%d"),
                    *Role, Driver->PacketSimulationSettings.PktLagMin, Driver->PacketSimulationSettings.PktLagMax,
                    Driver->PacketSimulationSettings.PktLoss);
            }
            if (bServer && Stage == 0) return Setup(World);
            auto Found = Players(World);
            if (bServer && Found.Num() == 1) Write(TEXT("first.ready"), TEXT("ready"));
            if (Found.Num() != 2) return true;
            auto* First = Found[0]; auto* Second = Found[1];

            if (bServer)
            {
                if (!Guardian.IsValid())
                {
                    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                    Guardian = World->SpawnActor<ARPGNonPlayerCharacter>(LoadClass<ARPGNonPlayerCharacter>(nullptr,
                        TEXT("/Game/Blueprints/Character/NPC/Gruntling/Guardian/BP_Gruntling_Guardian.BP_Gruntling_Guardian_C")),
                        First->GetActorLocation() + FVector(-160,0,6), FRotator::ZeroRotator, Params);
                    if (!Guardian.IsValid()) return Fail(TEXT("GuardianSpawn"));
                    Guardian->bAlwaysRelevant = true;
                    Guardian->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
                }
                if (auto* AI = Cast<AAIController>(Guardian->GetController()))
                {
                    if (AI->GetBrainComponent()) AI->GetBrainComponent()->StopLogic(TEXT("Just guard natural attack proof"));
                    AI->StopMovement();
                }
                if (!Guardian->IsNPCStartUpDataReady() || !Guardian->GetPawnCombatComponent()->GetCharacterCurrentEquippedWeapon()) return true;
                if (!FPaths::FileExists(Directory / TEXT("owner.ready")) || !FPaths::FileExists(Directory / TEXT("observer.ready"))) return true;
                const double Now = World->GetTimeSeconds();
                if (Stage == 1 && Phase == 0 && Next == 0.)
                {
                    // Let startup hitches and the initial ping samples settle before timing real inputs.
                    Next = Now + 12.;
                    Deadline = FPlatformTime::Seconds() + 240.;
                }
                if (Stage == 4) return TickCastFlights(Now);
                if (Stage == 1)
                {
                    if (Now < Next || RPGCombatControl::IsActionBlocked(First) || RPGCombatControl::IsActionBlocked(Second)
                        || Guardian->GetMesh()->GetAnimInstance()->IsAnyMontagePlaying()
                        || First->GetRPGAbilitySystemComponent()->GetAnimatingAbility() || Second->GetRPGAbilitySystemComponent()->GetAnimatingAbility()
                        || First->GetRPGAbilitySystemComponent()->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible) || Second->GetRPGAbilitySystemComponent()->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)) return true;
                    // Both recipients stand in the same attack volume; no direct hit dispatch.
                    const FVector Center(0, 0, 100);
                    for (int32 i=0; i<Found.Num(); ++i)
                    {
                        auto* P = Found[i];
                        auto* Security = P->FindComponentByClass<URPGSecurityValidationComponent>();
                        if (!Security || !Security->BeginMovementAuthorization(2.f, 3000.f, TEXT("JustGuard.ProofSetup")).IsValid()) return Fail(TEXT("PositionAuthorization"));
                        // Keep both test recipients in the same real collision volume.
                        // CMC penetration resolution must not push one out between attacks.
                        P->GetCharacterMovement()->DisableMovement();
                        P->SetActorLocationAndRotation(Center, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
                        P->GetCharacterMovement()->StopMovementImmediately();
                    }
                    Guardian->SetActorLocation(Center + FVector(-160,0,6), false, nullptr, ETeleportType::TeleportPhysics);
                    Guardian->SetActorRotation(FRotator::ZeroRotator);
                    HPBefore = {HP(First), HP(Second)};
                    ++Phase; bAttackSeen = bOwnerControlSeen = false; Next = Now + 1.; Stage = 2;
                    return true;
                }
                if (Stage == 2 && Now >= Next)
                {
                    auto* Attack = LoadClass<UGameplayAbility>(nullptr, TEXT("/Game/Blueprints/Character/NPC/Gruntling/GameplayAbility/GA_Guardian_Melee2.GA_Guardian_Melee2_C"));
                    if (!Guardian->GetRPGAbilitySystemComponent()->TryActivateAbilityByClass(Attack, false)) return Fail(TEXT("AuthoredAttackActivation"));
                    Next = Now + 4.; Stage = 3;
                }
                if (Stage == 3)
                {
                    auto* Warning = Guardian->FindComponentByClass<URPGJustGuardTelegraphComponent>();
                    bAttackSeen |= Warning && Warning->HasGuardWarning();
                    bOwnerControlSeen |= RPGCombatControl::IsActionBlocked(First);
                    if (Now < Next) return true;
                    const int32 G1 = Confirmations.FindRef(First), G2 = Confirmations.FindRef(Second);
                    const FString Observation = FString::Printf(TEXT("phase=%d warning=%d owner=%g->%g observer=%g->%g guardCounts=%d,%d controlOwner=%d"),
                        Phase, bAttackSeen, HPBefore[0], HP(First), HPBefore[1], HP(Second), G1, G2, bOwnerControlSeen);
                    UE_LOG(LogTemp, Display, TEXT("JUST_GUARD_OBSERVATION %s"), *Observation);
                    Write(FString::Printf(TEXT("server.phase%d"), Phase), Observation);
                    if (!bAttackSeen) return Fail(TEXT("MissingWarning"));
                    if (bCastFeedback)
                    {
                        Stage = Phase == 2 ? 4 : 1;
                        Next = Now + 2.;
                        return true;
                    }
                    if (Phase <= 2 && (HP(First) != HPBefore[0] || G1 != Phase || bOwnerControlSeen))
                        return Fail(TEXT("OwnerGuardMismatch"));
                    if (Phase == 3 && (HP(First) >= HPBefore[0] || HP(Second) >= HPBefore[1] || G1 != 2 || G2 != 1 ||
                        !FPaths::FileExists(Directory / TEXT("owner.late"))))
                        return Fail(TEXT("LatePressGrantedProtectionOrNotAttempted"));
                    if ((Phase == 1 && (HP(Second) >= HPBefore[1] || G2 != 0)) ||
                        (Phase == 2 && (HP(Second) != HPBefore[1] || G2 != 1))) return Fail(TEXT("PartyIndependenceMismatch"));
                    if (Phase == 3) { Write(TEXT("server.result"), TEXT("PASS two natural guard windows, party isolation, late input rejected")); Stage = 99; }
                    else { Stage = 1; Next = Now + 2.; }
                }
            }
            else
            {
                if (!Guardian.IsValid()) for (TActorIterator<ARPGNonPlayerCharacter> It(World); It; ++It) { Guardian = *It; break; }
                if (!Guardian.IsValid()) return true;
                auto* Local = First->IsLocallyControlled() ? First : Second->IsLocallyControlled() ? Second : nullptr;
                if (!Local) return true;
                auto* PC = Cast<ARPGPlayerController>(Local->GetController());
                auto* Subsys = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
                auto* Action = PC && PC->GetInputConfig() ? PC->GetInputConfig()->FindAbilityInputActionByTag(RPGGameplayTags::InputTag_MustBeHeld_Block) : nullptr;
                if (!Subsys || !Action || !Subsys->GetPlayerInput() || !Subsys->QueryKeysMappedToAction(Action).Contains(EKeys::C)) return true;
                if (Stage == 0)
                {
                    if (!LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Blueprints/Character/NPC/Gruntling/Anim/Montage/AM_Guardian_MeleeAttack.AM_Guardian_MeleeAttack")))
                        return Fail(TEXT("GuardianAttackMontage"));
                    Deadline = FPlatformTime::Seconds() + 240.;
                    if (bCastFeedback && Role == TEXT("owner"))
                    {
                        const FVector Eye(-80, -420, 205);
                        const FRotator View = (FVector(-80, 0, 135) - Eye).Rotation();
                        if (auto* Camera = World->SpawnActor<ACameraActor>(Eye, View))
                            PC->SetViewTarget(Camera);
                        if (FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardCapture")))
                        {
                            RecordedMix = Cast<USoundSubmix>(GetDefault<UAudioSettings>()->MasterSubmix.TryLoad());
                            if (!RecordedMix.IsValid()) return Fail(TEXT("NoMasterSubmix"));
                            RecordedMix->StartRecordingOutput(World, 30.f);
                            Write(TEXT("owner.audio-start"), FDateTime::UtcNow().ToIso8601());
                        }
                    }
                    Write(Role + TEXT(".ready"), TEXT("real C mapping ready"));
                    Stage = 1;
                }
                const auto* Warning = Guardian->FindComponentByClass<URPGJustGuardTelegraphComponent>();
                if (Role == TEXT("owner") && FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardCapture")) &&
                    Warning && Warning->HasGuardWarning() && World->GetGameState())
                {
                    const auto& State = Warning->GetWarning();
                    const double Remaining = State.ImpactServerTime - World->GetGameState()->GetServerWorldTimeSeconds();
                    if (State.Serial != CueCaptured && Remaining > .28 && Remaining <= .55)
                    {
                        CueCaptured = State.Serial;
                        FScreenshotRequest::RequestScreenshot(Directory / FString::Printf(TEXT("Cue%u.png"), State.Serial), false, false);
                    }
                }
                if (bCastFeedback)
                {
                    if (FPaths::FileExists(Directory / TEXT("server.result")))
                    {
                        if (RecordedMix.IsValid())
                            RecordedMix->StopRecordingOutput(World, EAudioRecordingExportType::WavFile, TEXT("CastMix"), Directory);
                        Write(Role + TEXT(".result"), TEXT("PASS cast sequence finished"));
                        Stage = 99;
                    }
                    return true;
                }
                if (Warning && Warning->HasGuardWarning() && World->GetGameState())
                {
                    const auto& State = Warning->GetWarning();
                    const double Remaining = State.ImpactServerTime - World->GetGameState()->GetServerWorldTimeSeconds();
                    const double ArrivalRemaining = Warning->GetLocalInputArrivalRemaining(PC);
                    if (State.Serial == 3 && Role == TEXT("owner") && !bLateInjected)
                        LateImpactTime = State.ImpactServerTime;
                    if (State.Serial <= 2 && State.Serial != PressedSerial && ArrivalRemaining > .02 && ArrivalRemaining <= .16)
                    {
                        PressedSerial = State.Serial;
                        if (Role == TEXT("owner") || State.Serial >= 2)
                        {
                            Subsys->GetPlayerInput()->InjectInputForAction(Action, FInputActionValue(true));
                            UE_LOG(LogTemp, Display, TEXT("JUST_GUARD_INPUT Role=%s Serial=%u Remaining=%.3f ArrivalRemaining=%.3f PingMs=%.1f"), *Role, State.Serial, Remaining, ArrivalRemaining, Local->GetPlayerState()->GetPingInMilliseconds());
                        }
                    }
                }
                if (Role == TEXT("owner") && !bLateInjected && LateImpactTime > 0. &&
                    World->GetGameState() && World->GetGameState()->GetServerWorldTimeSeconds() >= LateImpactTime + .25)
                {
                    bLateInjected = true;
                    Subsys->GetPlayerInput()->InjectInputForAction(Action, FInputActionValue(true));
                    Write(TEXT("owner.late"), TEXT("fresh input intentionally after the actual attack"));
                    UE_LOG(LogTemp, Display, TEXT("JUST_GUARD_LATE_INPUT Role=owner"));
                }
                const auto* Anim = First->GetMesh()->GetAnimInstance();
                const auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
                if (Montage && Montage->GetName() == TEXT("AM_BlockMontage"))
                {
                    bOwnerPoseSeen = true;
                    if (Role == TEXT("owner") && FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardCapture")) &&
                        Confirmations.FindRef(First) > SuccessCaptured && Anim->Montage_GetPosition(Montage) > .15f)
                    {
                        SuccessCaptured = Confirmations.FindRef(First);
                        FScreenshotRequest::RequestScreenshot(Directory / FString::Printf(TEXT("Success%d.png"), SuccessCaptured), false, false);
                    }
                }
                if (FPaths::FileExists(Directory / TEXT("server.result")) && Confirmations.FindRef(First) >= 2 && Confirmations.FindRef(Second) >= 1 &&
                    (Role != TEXT("owner") || bLateInjected))
                {
                    Write(Role + TEXT(".result"), FString::Printf(TEXT("PASS replicated success feedback: owner=2 observer=1 poseSeen=%d"), bOwnerPoseSeen));
                    Stage = 99;
                }
            }
            return true;
        }
    };

    static const FDelegateHandle Register = FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
    {
        if (!FParse::Param(FCommandLine::Get(), TEXT("RPGJustGuardNetworkProof"))) return;
        auto Probe = MakeShared<FProbe>();
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float Delta){return Probe->Tick(Delta);}), .02f);
    });
}
#endif
