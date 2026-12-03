#include "Component/Combat/RPGJustGuardComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGBaseCharacter.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/TextRenderComponent.h"
#include "Controller/RPGPlayerController.h"
#include "DataAsset/Input/DataAsset_InputConfig.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"
#include "Riding/RPGRidingComponent.h"
#include "RPGGameplayTags.h"
#include "RPGInputTags.h"
#include "Security/RPGDungeonGameplayAuthority.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGJustGuardComponent)

DEFINE_LOG_CATEGORY_STATIC(LogRPGJustGuard, Log, All);

namespace
{
    constexpr double WarningLead = .65;
    constexpr double MinimumWarningAge = .10;
    constexpr float TimingTolerance = .025f;
    // Two bounded copies on later ticks avoid a single lost datagram or
    // reliable-RPC head-of-line delay. No automatic repeat of a held key.
    constexpr float RetrySpacing = .025f;
    constexpr double RetryBudget = .125;

    double ServerClock(const UWorld& World)
    {
        const AGameStateBase* Clock = World.GetGameState();
        return Clock ? Clock->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
    }

    bool IsLiving(const AActor* Actor)
    {
        auto* ASC = IsValid(Actor) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Actor)) : nullptr;
        const auto* Attributes = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
        return ASC && ASC->GetAvatarActor() == Actor && Attributes
            && FMath::IsFinite(Attributes->GetCurrentHealth()) && Attributes->GetCurrentHealth() > 0.f && !Actor->IsActorBeingDestroyed()
            && !ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)
            && !IsDungeonGameplayRevoked(Actor);
    }

    bool IsUnblockable(const AActor* Attacker)
    {
        auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Attacker));
        return ASC && ASC->HasMatchingGameplayTag(RPGGameplayTags::NPC_Status_Unblockable);
    }

    bool IsWeaponCollisionNotify(const FAnimNotifyEvent& Notify)
    {
        // The existing authored BP has the matching begin/end collision lifecycle.
        // Other attack types are deliberately not inferred from animation names.
        return Notify.NotifyStateClass && Notify.bTriggerOnDedicatedServer
            && Notify.NotifyStateClass->GetClass()->GetPathName() ==
               TEXT("/Game/Blueprints/Character/Player/Anim/AnimNotifyState/ANS_ToggleWeaponCollision.ANS_ToggleWeaponCollision_C");
    }

    UAnimInstance* GetAnimation(const ACharacter* Character)
    {
        return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    }

    FText GuardKeyText(APlayerController* Controller)
    {
        const auto* PC = Cast<ARPGPlayerController>(Controller);
        const auto* Config = PC ? PC->GetInputConfig() : nullptr;
        auto* Action = Config ? Config->FindAbilityInputActionByTag(RPGGameplayTags::InputTag_MustBeHeld_Block) : nullptr;
        auto* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
        const TArray<FKey> Keys = Subsystem && Action ? Subsystem->QueryKeysMappedToAction(Action) : TArray<FKey>();
        return Keys.IsEmpty() ? FText::FromString(TEXT("C")) : Keys[0].GetDisplayName();
    }
}

bool FRPGJustGuardAttempt::Press(double Now)
{
    if (!FMath::IsFinite(Now) || Now < NextPressAt) return false;
    PressedAt = Now;
    NextPressAt = Now + Window + MissRecovery;
    bArmed = true;
    return true;
}

bool FRPGJustGuardAttempt::Consume(double Now)
{
    if (!FMath::IsFinite(Now) || !IsArmed(Now)) return false;
    bArmed = false;
    NextPressAt = FMath::Max(Now, PressedAt + MinimumPressInterval);
    return true;
}

bool FRPGJustGuardRequestSequence::Accept(uint32 Sequence)
{
    if (Sequence == 0) return false;
    // Serial-number arithmetic accepts forward movement across wrap, but
    // never accepts an older/out-of-order copy as a new press.
    if (Latest != 0)
    {
        const uint32 Distance = Sequence - Latest;
        if (Distance == 0 || Distance >= 0x80000000u) return false;
    }
    Latest = Sequence;
    return true;
}

double FRPGJustGuardPresentationTiming::InputArrivalLead(double RoundTripPingMs)
{
    // A replicated GameState clock can lag by a receive leg as well as the
    // outgoing input leg. Use the local measured RTT, bounded to avoid making
    // stale/high startup ping turn a near-timed press into an early miss.
    return FMath::IsFinite(RoundTripPingMs)
        ? FMath::Clamp(RoundTripPingMs * .001, 0., MaxAdvanceSeconds) : 0.;
}

double FRPGJustGuardPresentationTiming::InputArrivalRemaining(
    double ImpactServerTime, double EstimatedServerNow, double RoundTripPingMs)
{
    return ImpactServerTime - EstimatedServerNow - InputArrivalLead(RoundTripPingMs);
}

URPGJustGuardComponent::URPGJustGuardComponent()
{
    SetIsReplicatedByDefault(true);
    SuccessMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/Blueprints/Character/Player/Anim/Montage/AM_BlockMontage.AM_BlockMontage")));
    SuccessEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Assets/Niagara/Impact/NS_BlockImpact.NS_BlockImpact")));
    SuccessSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Assets/Sounds/Weapons/Block/SC_BlockedMelee.SC_BlockedMelee")));
}

void URPGJustGuardComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        LoadedMontage = SuccessMontage.LoadSynchronous();
        LoadedEffect = SuccessEffect.LoadSynchronous();
        LoadedSound = SuccessSound.LoadSynchronous();
    }
}

void URPGJustGuardComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelPendingRetries();
    Attempt.Invalidate();
    ReceivedRequests.Reset();
    RequestController.Reset();
    LocalRequestController.Reset();
    PressController.Reset();
    Super::EndPlay(Reason);
}

bool URPGJustGuardComponent::CanGuard() const
{
    const auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!Player || !Player->GetController() || !IsLiving(Player) || RPGCombatControl::IsActionBlocked(Player))
        return false;
    const auto* ASC = Player->GetRPGAbilitySystemComponent();
    if (!ASC || ASC->GetAnimatingAbility() || ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible))
        return false;
    const auto* Riding = Player->FindComponentByClass<URPGRidingComponent>();
    return !Riding || Riding->GetRidingState().Mode == ERPGRidingMode::OnFoot;
}

void URPGJustGuardComponent::CancelPendingRetries()
{
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(RetryTimer);
    }
}

void URPGJustGuardComponent::RequestJustGuard()
{
    const auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!Player || !Player->IsLocallyControlled() || !Player->GetController() || !GetWorld()) return;
    CancelPendingRetries();
    if (LocalRequestController.Get() != Player->GetController())
    {
        LocalRequestController = Player->GetController();
        LocalSequence = 0;
    }
    if (++LocalSequence == 0) ++LocalSequence;
    const uint32 Revision = Player->GetCombatPresentationRevision();
    LocalPressTime = GetWorld()->GetTimeSeconds();
    LastLocalSendFrame = GFrameCounter;
    ServerRequestJustGuard(LocalSequence, Revision);

    if (GetNetMode() == NM_Client)
    {
        // The payload is identical for all three packets. No target, claimed
        // hit time or prediction is supplied to the server.
        auto& Timers = GetWorld()->GetTimerManager();
        Timers.SetTimer(RetryTimer,
            FTimerDelegate::CreateUObject(this, &ThisClass::RepeatGuardRequest, LocalSequence, Revision, uint8(2)),
            RetrySpacing, false);
    }
}

void URPGJustGuardComponent::RepeatGuardRequest(uint32 Sequence, uint32 RecoveryRevision, uint8 CopiesRemaining)
{
    const auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!Player || !GetWorld() || !CopiesRemaining || !Player->IsLocallyControlled() || GetNetMode() != NM_Client ||
        !LocalRequestController.IsValid() || LocalRequestController.Get() != Player->GetController() ||
        Sequence != LocalSequence || RecoveryRevision != Player->GetCombatPresentationRevision() ||
        GetWorld()->GetTimeSeconds() - LocalPressTime > RetryBudget) return;

    auto& Timers = GetWorld()->GetTimerManager();
    // A timer can become due inside the same engine frame in which it was
    // created (especially during a long frame). Defer rather than enqueue
    // multiple copies together. The bounded local budget expires stale retries.
    if (GFrameCounter == LastLocalSendFrame)
    {
        RetryTimer = Timers.SetTimerForNextTick(
            FTimerDelegate::CreateUObject(this, &ThisClass::RepeatGuardRequest, Sequence, RecoveryRevision, CopiesRemaining));
        return;
    }
    LastLocalSendFrame = GFrameCounter;
    ServerRequestJustGuard(Sequence, RecoveryRevision);
    if (CopiesRemaining > 1)
    {
        Timers.SetTimer(RetryTimer,
            FTimerDelegate::CreateUObject(this, &ThisClass::RepeatGuardRequest, Sequence, RecoveryRevision, uint8(CopiesRemaining - 1)),
            RetrySpacing, false);
    }
}

void URPGJustGuardComponent::ServerRequestJustGuard_Implementation(uint32 Sequence, uint32 RecoveryRevision)
{
    auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!Player || !Player->HasAuthority() || !GetWorld() || !Player->GetController()) return;
    if (RequestController.Get() != Player->GetController())
    {
        RequestController = Player->GetController();
        ReceivedRequests.Reset();
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (!ReceivedRequests.Accept(Sequence))
    {
        UE_LOG(LogRPGJustGuard, Verbose, TEXT("JustGuardDuplicate Pawn=%s Sequence=%u Time=%.4f"), *GetNameSafe(Player), Sequence, Now);
        return;
    }

    if (RecoveryRevision != Player->GetCombatPresentationRevision() || !CanGuard() || !Attempt.Press(Now))
    {
        UE_LOG(LogRPGJustGuard, Verbose, TEXT("JustGuardRejected Pawn=%s Sequence=%u Time=%.4f"), *GetNameSafe(Player), Sequence, Now);
        return;
    }

    PressController = Player->GetController();
    PressRecoveryRevision = Player->GetCombatPresentationRevision();
    UE_LOG(LogRPGJustGuard, Verbose, TEXT("JustGuardAccepted Pawn=%s Sequence=%u Time=%.4f"), *GetNameSafe(Player), Sequence, Now);
}

bool URPGJustGuardComponent::TryConsumeGuard(APawn& Attacker, const AActor& Threat)
{
    auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!Player || !Player->HasAuthority() || !Attacker.HasAuthority() || !Threat.HasAuthority() ||
        !GetWorld() || Threat.GetWorld() != GetWorld() || Attacker.GetWorld() != GetWorld() ||
        (&Threat != &Attacker && Threat.GetInstigator() != &Attacker) ||
        !URPGCombatFunctionLibrary::IsTargetPawnHostile(&Attacker, Player) || IsUnblockable(&Attacker))
        return false;

    const auto* Telegraph = Threat.FindComponentByClass<URPGJustGuardTelegraphComponent>();
    if (!Telegraph || !Telegraph->IsGuardableImpact()) return false;
    UE_LOG(LogRPGJustGuard, Verbose, TEXT("JustGuardImpact Pawn=%s Time=%.4f Armed=%d"),
        *GetNameSafe(Player), GetWorld()->GetTimeSeconds(), Attempt.IsArmed(GetWorld()->GetTimeSeconds()));
    if (!CanGuard() || PressController.Get() != Player->GetController() ||
        PressRecoveryRevision != Player->GetCombatPresentationRevision())
    {
        Attempt.Invalidate();
        return false;
    }

    if (!Attempt.Consume(GetWorld()->GetTimeSeconds())) return false;
    const FVector TowardThreat = (Threat.GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
    const FVector Impact = Player->GetActorLocation() + TowardThreat * 45.f + FVector(0, 0, 45.f);
    MulticastGuardSuccess(Impact);
    return true;
}

void URPGJustGuardComponent::MulticastGuardSuccess_Implementation(FVector_NetQuantize ImpactLocation)
{
    if (!GetWorld()) return;
    auto* Player = Cast<ARPGPlayer>(GetOwner());
    if (!IsValid(Player)) return;
    OnGuardConfirmed.Broadcast();
    if (GetNetMode() == NM_DedicatedServer) return;
    if (LoadedEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LoadedEffect, ImpactLocation);
    if (LoadedSound) UGameplayStatics::PlaySoundAtLocation(this, LoadedSound, ImpactLocation);
    // Cosmetic only: never replace the ASC's active montage or grant any immunity tag.
    const auto* ASC = Player->GetRPGAbilitySystemComponent();
    auto* Anim = GetAnimation(Player);
    if (Anim && LoadedMontage && ASC && !ASC->GetAnimatingAbility()
        && !RPGCombatControl::IsActionBlocked(Player))
        Anim->Montage_Play(LoadedMontage, 3.5f);
}

URPGJustGuardTelegraphComponent::URPGJustGuardTelegraphComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    CastEffectMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Effects/JustGuard/M_JustGuardCastRing.M_JustGuardCastRing")));
    CastSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Assets/Sounds/Weapons/SW_Ding_1.SW_Ding_1")));
}

void URPGJustGuardTelegraphComponent::BeginPlay()
{
    Super::BeginPlay();
    // Only the server samples NPC poses. Clients render the replicated warning.
    if (GetNetMode() == NM_DedicatedServer && !GetOwner()->IsA<ARPGNonPlayerCharacter>())
        SetComponentTickEnabled(false);
    if (GetNetMode() != NM_DedicatedServer && GetOwner()->IsA<ARPGNonPlayerCharacter>())
    {
        LoadedCastMaterial = CastEffectMaterial.LoadSynchronous();
        LoadedCastSound = CastSound.LoadSynchronous();
        CastAttenuation = NewObject<USoundAttenuation>(this);
        CastAttenuation->Attenuation.AttenuationShapeExtents.X = 250.f;
        CastAttenuation->Attenuation.FalloffDistance = 2000.f;
    }
}

void URPGJustGuardTelegraphComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopCastCue();
    if (Marker) Marker->DestroyComponent();
    Marker = nullptr;
    Super::EndPlay(Reason);
}

void URPGJustGuardTelegraphComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, State);
}

void URPGJustGuardTelegraphComponent::ClearWarning()
{
    if (State.bActive)
    {
        State.bActive = false;
        GetOwner()->ForceNetUpdate();
    }
    AnnouncedMontage.Reset();
    AnnouncedInstance = AnnouncedNotify = INDEX_NONE;
    LastMontagePosition = -1.f;
}

void URPGJustGuardTelegraphComponent::BeginProjectileWarning(bool bReplicatedFlight)
{
    if (!GetOwner()->HasAuthority() || !GetWorld()) return;
    const auto* Shooter = GetOwner()->GetInstigator();
    if (!bAllowProjectileGuard || !Cast<ARPGNonPlayerCharacter>(Shooter) || IsUnblockable(Shooter))
    {
        ClearWarning();
        return;
    }
    AnnouncedAt = GetWorld()->GetTimeSeconds();
    State.bActive = State.bProjectile = true;
    ++State.Serial;
    State.ImpactServerTime = State.EndServerTime = 0.;
    if (bReplicatedFlight || GetNetMode() == NM_Standalone)
    {
        if (auto* Source = Shooter->FindComponentByClass<URPGJustGuardTelegraphComponent>())
            Source->MulticastProjectileCast(++Source->NextProjectileCastSerial, ServerClock(*GetWorld()) + WarningLead);
    }
    GetOwner()->ForceNetUpdate();
}

void URPGJustGuardTelegraphComponent::EndProjectileWarning()
{
    if (GetOwner()->HasAuthority()) ClearWarning();
}

void URPGJustGuardTelegraphComponent::UpdateMeleeWarning()
{
    auto* NPC = Cast<ARPGNonPlayerCharacter>(GetOwner());
    auto* Anim = GetAnimation(NPC);
    auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    const auto* Instance = Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    if (!NPC || !Instance || !IsLiving(NPC) || IsUnblockable(NPC) || RPGCombatControl::IsActionBlocked(NPC))
    {
        ClearWarning();
        return;
    }
    const float Position = Anim->Montage_GetPosition(Montage);
    const float Rate = Anim->Montage_GetPlayRate(Montage) * Montage->RateScale;
    if (Rate <= KINDA_SMALL_NUMBER) { ClearWarning(); return; }
    const int32 Section = Montage->GetSectionIndexFromPosition(Position);
    float SectionStart = 0.f, SectionEnd = Montage->GetPlayLength();
    if (Section != INDEX_NONE) Montage->GetSectionStartAndEndTime(Section, SectionStart, SectionEnd);

    int32 Candidate = INDEX_NONE;
    for (int32 Index = 0; Index < Montage->Notifies.Num(); ++Index)
    {
        const auto& Notify = Montage->Notifies[Index];
        const float Start = Notify.GetTriggerTime();
        if (!IsWeaponCollisionNotify(Notify) || Start < SectionStart - TimingTolerance ||
            Start >= SectionEnd || Position > Notify.GetEndTriggerTime() + TimingTolerance ||
            (Start - Position) / Rate > WarningLead) continue;
        if (Candidate == INDEX_NONE || Start < Montage->Notifies[Candidate].GetTriggerTime()) Candidate = Index;
    }
    if (Candidate == INDEX_NONE) { ClearWarning(); return; }
    const auto& Notify = Montage->Notifies[Candidate];
    const bool bNew = !State.bActive || AnnouncedMontage.Get() != Montage ||
        AnnouncedInstance != Instance->GetInstanceID() || AnnouncedNotify != Candidate ||
        Position + TimingTolerance < LastMontagePosition;

    if (bNew)
    {
        ClearWarning();
        // A jump straight into an active hit or late discovery never creates a
        // blockable hit without a preceding visual warning.
        if ((Notify.GetTriggerTime() - Position) / Rate < MinimumWarningAge) return;
        AnnouncedMontage = Montage;
        AnnouncedInstance = Instance->GetInstanceID();
        AnnouncedNotify = Candidate;
        AnnouncedAt = GetWorld()->GetTimeSeconds();
        State.bActive = true;
        State.bProjectile = false;
        ++State.Serial;
        State.ImpactServerTime = ServerClock(*GetWorld()) + (Notify.GetTriggerTime() - Position) / Rate;
        State.EndServerTime = State.ImpactServerTime + (Notify.GetEndTriggerTime() - Notify.GetTriggerTime()) / Rate;
        NPC->ForceNetUpdate();
    }
    else
    {
        // Keep the display aligned if an authored montage changes playback rate.
        const double ExpectedImpact = ServerClock(*GetWorld()) + (Notify.GetTriggerTime() - Position) / Rate;
        const double ExpectedEnd = ExpectedImpact + (Notify.GetEndTriggerTime() - Notify.GetTriggerTime()) / Rate;
        if (FMath::Abs(ExpectedImpact - State.ImpactServerTime) > .08 || FMath::Abs(ExpectedEnd - State.EndServerTime) > .08)
        {
            State.ImpactServerTime = ExpectedImpact;
            State.EndServerTime = ExpectedEnd;
            NPC->ForceNetUpdate();
        }
    }
    LastMontagePosition = Position;
}

bool URPGJustGuardTelegraphComponent::IsGuardableImpact() const
{
    if (!GetOwner()->HasAuthority() || !GetWorld() || !State.bActive ||
        GetWorld()->GetTimeSeconds() - AnnouncedAt < MinimumWarningAge) return false;
    if (State.bProjectile)
    {
        const auto* Shooter = GetOwner()->GetInstigator();
        return (GetNetMode() == NM_Standalone || GetOwner()->GetIsReplicated()) && Cast<ARPGNonPlayerCharacter>(Shooter) && !IsUnblockable(Shooter);
    }
    const auto* NPC = Cast<ARPGNonPlayerCharacter>(GetOwner());
    auto* Anim = GetAnimation(NPC);
    const auto* Montage = AnnouncedMontage.Get();
    const auto* Instance = Montage && Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    if (!NPC || !Instance || Instance->GetInstanceID() != AnnouncedInstance ||
        !Montage->Notifies.IsValidIndex(AnnouncedNotify) || !IsLiving(NPC) || IsUnblockable(NPC)) return false;
    const auto& Notify = Montage->Notifies[AnnouncedNotify];
    const float Position = Anim->Montage_GetPosition(Montage);
    return Position >= Notify.GetTriggerTime() - TimingTolerance &&
        Position <= Notify.GetEndTriggerTime() + TimingTolerance;
}

void URPGJustGuardTelegraphComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (GetOwner()->HasAuthority() && GetOwner()->IsA<ARPGNonPlayerCharacter>()) UpdateMeleeWarning();
    if (GetNetMode() != NM_DedicatedServer) UpdateMarker();
}

double URPGJustGuardTelegraphComponent::GetLocalInputArrivalRemaining(const APlayerController* Controller) const
{
    if (!GetWorld()) return TNumericLimits<double>::Max();
    double PingMs = 0.;
    if (GetNetMode() == NM_Client && Controller && Controller->IsLocalController())
    {
        if (const auto* PlayerState = Controller->GetPlayerState<APlayerState>())
            PingMs = PlayerState->GetPingInMilliseconds();
    }
    return FRPGJustGuardPresentationTiming::InputArrivalRemaining(
        State.ImpactServerTime, ServerClock(*GetWorld()), PingMs);
}

void URPGJustGuardTelegraphComponent::FLocalCastCue::Stop() const
{
    if (auto* Effect = Ring.Get()) Effect->DestroyComponent();
    if (auto* Audio = Sound.Get()) Audio->FadeOut(.04f, 0.f);
}

void URPGJustGuardTelegraphComponent::StopCastCue()
{
    MeleeCue.Stop();
    MeleeCue = {};
}

void URPGJustGuardTelegraphComponent::UpdateCastCue(double Now)
{
    if (State.bProjectile) return;
    if (Now >= State.ImpactServerTime)
    {
        StopCastCue();
        PresentedCastSerial = State.Serial;
        return;
    }
    if (PresentedCastSerial.IsSet() && PresentedCastSerial.GetValue() == State.Serial) return;

    StopCastCue();
    PresentedCastSerial = State.Serial;
    MeleeCue = PlayCastCue(GetOwner()->GetFName(), State.Serial);
}

void URPGJustGuardTelegraphComponent::MulticastProjectileCast_Implementation(uint32 CastSerial, double EndServerTime)
{
    if (GetNetMode() == NM_DedicatedServer || !GetWorld() || !GetWorld()->GetGameState() || GetOwner()->IsHidden()) return;
    const double Remaining = EndServerTime - ServerClock(*GetWorld());
    if (Remaining <= 0.) return;
    // The caster is already relevant. Passing a projectile reference here would delay the warning
    // until Iris finished resolving and loading the newly spawned projectile on the client.
    const FLocalCastCue Cue = PlayCastCue(TEXT("Projectile"), CastSerial);
    FTimerHandle Expiry;
    GetWorld()->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(this, [Cue]() { Cue.Stop(); }),
        FMath::Min(Remaining, WarningLead), false);
}

URPGJustGuardTelegraphComponent::FLocalCastCue URPGJustGuardTelegraphComponent::PlayCastCue(FName Threat, uint32 Serial)
{
    FLocalCastCue Cue;
    auto* Caster = Cast<ARPGNonPlayerCharacter>(GetOwner());
    if (!Caster) return Cue;
    const FVector Offset(0.f, 0.f, .45f * Caster->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
    if (LoadedCastMaterial)
    {
        auto* Ring = NewObject<UMaterialBillboardComponent>(Caster, NAME_None, RF_Transient);
        Ring->SetupAttachment(Caster->GetRootComponent());
        Ring->SetRelativeLocation(Offset);
        auto* Material = UMaterialInstanceDynamic::Create(LoadedCastMaterial, Ring);
        Material->SetScalarParameterValue(TEXT("CastStartTime"), GetWorld()->GetTimeSeconds());
        const float Size = Caster->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
        Ring->AddElement(Material, nullptr, false, Size, Size, nullptr);
        Ring->RegisterComponent();
        Cue.Ring = Ring;
    }
    if (LoadedCastSound)
    {
        Cue.Sound = UGameplayStatics::SpawnSoundAttached(LoadedCastSound, Caster->GetRootComponent(), NAME_None,
            Offset, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true, .8f, 1.f, 0.f, CastAttenuation);
    }
    UE_LOG(LogRPGJustGuard, Verbose, TEXT("JustGuardCastCue Caster=%s Threat=%s Serial=%u FX=%d Audio=%d"),
        *GetNameSafe(Caster), *Threat.ToString(), Serial, Cue.Ring.IsValid(), Cue.Sound.IsValid() && Cue.Sound->IsPlaying());
    return Cue;
}

void URPGJustGuardTelegraphComponent::UpdateMarker()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const double Now = GetWorld() ? ServerClock(*GetWorld()) : 0.;
    // Pooled projectiles acquire replication after FinishSpawning on their first launch.
    const bool bVisibleFlight = !State.bProjectile || !GetOwner()->HasAuthority() ||
        GetNetMode() == NM_Standalone || GetOwner()->GetIsReplicated();
    const bool bShow = State.bActive && bVisibleFlight && PC && PC->IsLocalController() &&
        !GetOwner()->IsHidden() && (State.bProjectile || Now <= State.EndServerTime + .12);
    if (!bShow)
    {
        StopCastCue();
        if (Marker) Marker->SetVisibility(false);
        return;
    }
    if (GetWorld()->GetGameState()) UpdateCastCue(Now);
    if (!Marker)
    {
        Marker = NewObject<UTextRenderComponent>(GetOwner(), NAME_None, RF_Transient);
        Marker->SetupAttachment(GetOwner()->GetRootComponent());
        Marker->SetHorizontalAlignment(EHTA_Center);
        Marker->SetVerticalAlignment(EVRTA_TextCenter);
        Marker->SetCastShadow(false);
        Marker->SetWorldSize(State.bProjectile ? 15.f : 34.f);
        Marker->RegisterComponent();
    }
    const auto* Character = Cast<ACharacter>(GetOwner());
    const float Height = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 65.f : 45.f;
    Marker->SetWorldLocation(GetOwner()->GetActorLocation() + FVector(0, 0, Height));
    FVector Eye; FRotator View;
    PC->GetPlayerViewPoint(Eye, View);
    Marker->SetWorldRotation((Eye - Marker->GetComponentLocation()).Rotation());
    const bool bNow = !State.bProjectile && GetLocalInputArrivalRemaining(PC) <= FRPGJustGuardAttempt::Window;
    Marker->SetTextRenderColor(bNow ? FColor(240, 255, 255) : FColor(25, 200, 255));
    const FString Key = GuardKeyText(PC).ToString();
    Marker->SetText(FText::FromString(State.bProjectile ? FString::Printf(TEXT("GUARD [%s]"), *Key) :
        FString::Printf(TEXT("%s  [%s]"), bNow ? TEXT("GUARD NOW") : TEXT("JUST GUARD"), *Key)));
    Marker->SetVisibility(true);
}
