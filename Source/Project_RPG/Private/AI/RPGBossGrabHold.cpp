#include "AI/RPGBossGrabHold.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Attribute/RPGAttributeSet.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/RPGSecurityValidationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/RPGPlayerController.h"
#include "Engine/Canvas.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "Net/UnrealNetwork.h"
#include "RPGGameplayTags.h"
#include "UObject/ConstructorHelpers.h"

const FName URPGBossGrabHold::WeaponBone(TEXT("weapon"));

FVector URPGBossGrabHold::GetBladePoint(const ACharacter& Boss, float Fraction)
{
	// SwordMan's skinned sword runs along weapon-local +Z. The pommel is at -25 cm.
	return Boss.GetMesh()->GetSocketTransform(WeaponBone).TransformPosition(
		FVector(0, 0, FMath::Lerp(10.f, 106.3f, Fraction)));
}

URPGBossGrabHold::URPGBossGrabHold()
{
	SetIsReplicatedByDefault(true);
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Pose(TEXT("/Game/Blueprints/Character/NPC/Raid/SwordManCombo/Presentation/AM_RaidImpaledPlayer"));
	HeldPose = Pose.Object;
}

void URPGBossGrabHold::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, State);
}

bool URPGBossGrabHold::BeginHold(ACharacter& Boss)
{
	ACharacter* Player = Cast<ACharacter>(GetOwner());
	auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Player);
	const auto* Stats = ASC ? ASC->GetSet<URPGAttributeSet>() : nullptr;
	if (!Player || !Player->HasAuthority() || !Player->IsPlayerControlled() || !Stats || Stats->GetCurrentHealth() <= 0
		|| IsHeld() || Player->GetAttachParentActor() || !Player->GetCharacterMovement()->IsMovingOnGround()
		|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Invincible)
		|| ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death)
		|| !Boss.GetMesh()->DoesSocketExist(WeaponBone)) return false;

	TArray<FGameplayAbilitySpecHandle> Interrupt;
	for (const auto& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive() || !RPGCombatControl::IsStunAffectedAbility(Spec.Ability)) continue;
		for (const UGameplayAbility* Instance : Spec.GetAbilityInstances())
			if (Instance && Instance->IsActive() && !Instance->CanBeCanceled()) return false;
		Interrupt.Add(Spec.Handle);
	}
	ReleaseTransform = Player->GetActorTransform();
	++State.Sequence;
	if (State.Sequence == 0) ++State.Sequence;
	State.Boss = &Boss;
	State.StartTime = GetWorld()->GetTimeSeconds();
	State.Deadline = State.StartTime + HoldSeconds;
	State.bAttempted = State.bExtended = false;
	const uint32 Sequence = State.Sequence;
	for (auto Handle : Interrupt) ASC->CancelAbilityHandle(Handle);
	if (!IsHeld() || State.Sequence != Sequence || !IsValid(&Boss) || !Player->IsPlayerControlled()
		|| Stats->GetCurrentHealth() <= 0) { Release(Sequence); return false; }

	if (auto* Security = Player->FindComponentByClass<URPGSecurityValidationComponent>())
		MovementAuthorization = Security->BeginMovementAuthorization(HoldSeconds + BonusSeconds + 1, 850.f, TEXT("RaidGrab"));
	auto* Move = Player->GetCharacterMovement();
	Move->StopMovementImmediately();
	Move->DisableMovement();
	bOwnsMovement = true;
	const FVector Hilt = GetBladePoint(Boss, 0.f);
	const FVector Blade = GetBladePoint(Boss, 1.f) - Hilt;
	const double Depth = FMath::Clamp(FVector::DotProduct(Player->GetActorLocation() - Hilt, Blade)
		/ FMath::Max(1., Blade.SizeSquared()), .2, .83);
	if (!Player->AttachToComponent(Boss.GetMesh(), FAttachmentTransformRules::KeepWorldTransform, WeaponBone))
	{
		Release(Sequence);
		return false;
	}
	Player->SetActorLocationAndRotation(Hilt + Depth * Blade - FVector::UpVector * 12.f,
		FRotator(0, Boss.GetActorRotation().Yaw + 180.f, 0));
	Player->ForceNetUpdate();
	OnRep_State();
	return true;
}

void URPGBossGrabHold::Release(uint32 Sequence, bool bDropAtBlade)
{
	if (!GetOwner()->HasAuthority() || !IsHeld() || State.Sequence != Sequence) return;
	ACharacter* Player = CastChecked<ACharacter>(GetOwner());
	ACharacter* Boss = State.Boss;
	State.Boss = nullptr;
	State.StartTime = State.Deadline = 0;
	// Only unwind the attachment this capture acquired. Another system may have taken the pawn.
	if (bOwnsMovement && (!Player->GetAttachParentActor() || Player->GetAttachParentActor() == Boss))
	{
		Player->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (!Player->IsActorBeingDestroyed())
		{
			if (!bDropAtBlade || !Player->TeleportTo(Player->GetActorLocation(), ReleaseTransform.Rotator()))
				Player->TeleportTo(ReleaseTransform.GetLocation(), ReleaseTransform.Rotator());
			if (Player->GetCharacterMovement()->MovementMode == MOVE_None)
				Player->GetCharacterMovement()->SetDefaultMovementMode();
		}
	}
	bOwnsMovement = false;
	if (auto* Security = Player->FindComponentByClass<URPGSecurityValidationComponent>())
		Security->EndMovementAuthorization(MovementAuthorization, true);
	MovementAuthorization.Invalidate();
	Player->ForceNetUpdate();
	OnRep_State();
}

void URPGBossGrabHold::RequestResist()
{
	UE_LOG(LogTemp, Verbose, TEXT("Grab resist request seq=%u previous=%u attempted=%d local=%d"), State.Sequence, RequestedSequence, State.bAttempted, CastChecked<APawn>(GetOwner())->IsLocallyControlled());
	if (IsHeld() && !State.bAttempted && RequestedSequence != State.Sequence && CastChecked<APawn>(GetOwner())->IsLocallyControlled())
	{
		RequestedSequence = State.Sequence;
		ServerResist(State.Sequence);
	}
}

void URPGBossGrabHold::ServerResist_Implementation(uint32 Sequence)
{
	const double Now = GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Verbose, TEXT("Grab resist received seq=%u current=%u age=%.3f attempted=%d"), Sequence, State.Sequence, Now-State.StartTime, State.bAttempted);
	if (!IsHeld() || !IsValid(State.Boss) || Sequence != State.Sequence || State.bAttempted || Now >= State.Deadline) return;
	State.bAttempted = true;
	const double Elapsed = Now - State.StartTime;
	State.bExtended = Elapsed >= ResistStart && Elapsed <= ResistEnd;
	if (State.bExtended) State.Deadline += BonusSeconds;
	GetOwner()->ForceNetUpdate();
}

void URPGBossGrabHold::OnRep_State()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!IsHeld()) { StopPresentation(); return; }
	if (PresentedSequence == State.Sequence) return;
	StopPresentation();
	PresentedSequence = State.Sequence;
	LocalHoldObservedAt = GetWorld()->GetTimeSeconds();
	ACharacter* Player = CastChecked<ACharacter>(GetOwner());
	if (Player->GetLocalRole() == ROLE_AutonomousProxy)
	{
		Player->GetCharacterMovement()->StopMovementImmediately();
		Player->GetCharacterMovement()->DisableMovement();
		bLocalMovementDisabled = true;
	}
	if (auto* Anim = CastChecked<ACharacter>(GetOwner())->GetMesh()->GetAnimInstance(); Anim && HeldPose)
	{
		// The reaction settles at 0.18 s and holds that pose for the remaining capture.
		const float StartPosition = FMath::Clamp(float(GetPresentationElapsed()), 0.f, .18f);
		if (Anim->Montage_Play(HeldPose, 1.f, EMontagePlayReturnType::MontageLength, StartPosition, false) > 0)
		{
			PoseInstance = Anim;
			if (auto* Inst = Anim->GetActiveInstanceForMontage(HeldPose)) PoseId = Inst->GetInstanceID();
		}
	}
	HUDHandle = AHUD::OnHUDPostRender.AddUObject(this, &ThisClass::DrawPrompt);
}

void URPGBossGrabHold::StopPresentation()
{
	if (bLocalMovementDisabled)
	{
		auto* Move = CastChecked<ACharacter>(GetOwner())->GetCharacterMovement();
		if (Move->MovementMode == MOVE_None) Move->SetDefaultMovementMode();
		bLocalMovementDisabled = false;
	}
	if (HUDHandle.IsValid()) AHUD::OnHUDPostRender.Remove(HUDHandle);
	HUDHandle.Reset();
	if (auto* Anim = PoseInstance.Get())
		if (auto* Inst = Anim->GetActiveInstanceForMontage(HeldPose); Inst && Inst->GetInstanceID() == PoseId)
			Anim->Montage_Stop(.12f, HeldPose);
	PoseInstance.Reset();
	PoseId = INDEX_NONE;
	PresentedSequence = 0;
}

double URPGBossGrabHold::GetPresentationElapsed() const
{
	const auto* World = GetWorld();
	const auto* Clock = World ? World->GetGameState() : nullptr;
	if (!World || !IsHeld()) return 0.;
	// The local pawn has been held at least since this sequence first replicated,
	// even while the game state's clock estimate is converging after join.
	const double Observed = PresentedSequence == State.Sequence ? World->GetTimeSeconds() - LocalHoldObservedAt : 0.;
	return FMath::Max(Observed, Clock ? Clock->GetServerWorldTimeSeconds() - State.StartTime : 0.);
}

void URPGBossGrabHold::DrawPrompt(AHUD* HUD, UCanvas* Canvas)
{
	if (!HUD || !Canvas || HUD->GetWorld() != GetWorld() || !IsHeld()) return;
	auto* PC = Cast<ARPGPlayerController>(HUD->GetOwningPlayerController());
	const auto* GS = GetWorld()->GetGameState();
	if (!PC || !PC->GetPawn() || !GS) return;
	const bool bVictim = PC->GetPawn() == GetOwner();
	if (!bVictim && PC->GetPawn()->GetSquaredDistanceTo(GetOwner()) > FMath::Square(4500.f)) return;
	const double Elapsed = GetPresentationElapsed();
	const bool bNow = Elapsed >= ResistStart && Elapsed <= ResistEnd;
	FText Text = NSLOCTEXT("RaidGrab", "Rescue", "보스를 무력화해 동료를 구출하세요");
	if (bVictim)
	{
		if (State.bExtended) Text = NSLOCTEXT("RaidGrab", "Extended", "저항 성공 · 구출 시간 연장");
		else if (State.bAttempted || Elapsed > ResistEnd) Text = NSLOCTEXT("RaidGrab", "Impaled", "검에 꿰임 · 동료가 구출할 수 있습니다");
		else if (!bNow) Text = NSLOCTEXT("RaidGrab", "Ready", "회피 키로 저항할 준비");
		else Text = FText::Format(NSLOCTEXT("RaidGrab", "Press", "지금 저항 [{0}]"), PC->GetCurrentKeyForTag(RPGGameplayTags::InputTag_Roll).GetDisplayName());
	}
	const FString Line = FString::Printf(TEXT("%s   %.1fs"), *Text.ToString(), FMath::Max(0., State.Deadline - State.StartTime - Elapsed));
	float Width, Height;
	HUD->GetTextSize(Line, Width, Height, nullptr, 1.35f);
	HUD->DrawText(Line, bVictim && bNow && !State.bAttempted ? FLinearColor::Yellow : FLinearColor::White,
		(Canvas->ClipX - Width) * .5f, Canvas->ClipY * .35f, nullptr, 1.35f);
}

void URPGBossGrabHold::EndPlay(EEndPlayReason::Type Reason)
{
	if (GetOwner()->HasAuthority()) Release(State.Sequence);
	StopPresentation();
	Super::EndPlay(Reason);
}

