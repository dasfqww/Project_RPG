#include "RegionTravel/RPGRegionTravelComponent.h"
#include "RegionTravel/RPGRegionGate.h"
#include "Component/RPGItemCommandComponent.h"
#include "Net/UnrealNetwork.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Online/RPGOnlineLobbySubsystem.h"
#include "Town/RPGTownCharacterComponent.h"
#include "Engine/GameInstance.h"
#include "UI/Loading/RPGExperienceLoadingScreen.h"
#include "UI/Notice/RPGPlayerNoticeWidget.h"
#include "Component/UI/PlayerUIComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "TimerManager.h"

namespace
{
	FName LevelName(const ARPGRegionGate& Gate)
	{
		return Gate.RegionLevel.IsNull() ? NAME_None :
			FName(UWorld::RemovePIEPrefix(Gate.RegionLevel.ToSoftObjectPath().GetLongPackageName()));
	}

	bool RequestLevel(UWorld* World, FName Name, bool bLoad)
	{
		if (Name.IsNone()) return true;
		ULevelStreaming* Level = UGameplayStatics::GetStreamingLevel(World, Name);
		if (!Level) return false;
		Level->SetShouldBeLoaded(bLoad);
		Level->SetShouldBeVisible(bLoad);
		return true;
	}

	bool IsVisible(UWorld* World, FName Name)
	{
		if (Name.IsNone()) return true;
		const ULevelStreaming* Level = UGameplayStatics::GetStreamingLevel(World, Name);
		return Level && Level->IsLevelVisible();
	}

	FGameplayTagContainer PlayerAbilities()
	{
		return FGameplayTagContainer(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability")));
	}
}

URPGRegionTravelComponent::URPGRegionTravelComponent()
{
	SetIsReplicatedByDefault(true);
}

void URPGRegionTravelComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, RegionCharacterId, COND_OwnerOnly);
}

bool URPGRegionTravelComponent::IsRegionCharacter(const FString& CharacterId) const
{
	FGuid Parsed;
	return RegionCharacterId.IsValid() && FGuid::Parse(CharacterId, Parsed) && RegionCharacterId == Parsed;
}

bool URPGRegionTravelComponent::HasDungeonEntryPermit() const
{
	return bEntryHeld && EntryRequest.IsValid() && FPlatformTime::Seconds() < PermitUntil;
}

bool URPGRegionTravelComponent::RequestDungeonEntry()
{
	auto* PC = Cast<APlayerController>(GetOwner());
	auto* GI = PC ? PC->GetGameInstance() : nullptr;
	const auto* Lobby = GI ? GI->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	if (EntryRequest.IsValid() || !Lobby || !Lobby->CanEnterDungeonFromRegion(PC)) return false;
	EntryRequest = FGuid::NewGuid();
	// Start the local deadline before the RPC so a delayed acknowledgement
	// cannot make the client believe a released reservation is still held.
	PermitUntil = FPlatformTime::Seconds() + 12.;
	GetWorld()->GetTimerManager().SetTimer(EntryTimer, this, &ThisClass::ExpireDungeonEntry, 12.f);
	ServerHoldDungeonEntry(EntryRequest);
	return true;
}

void URPGRegionTravelComponent::ServerHoldDungeonEntry_Implementation(FGuid Request)
{
	auto* PC = Cast<APlayerController>(GetOwner());
	auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const auto* Seat = PC ? PC->FindComponentByClass<URPGTownCharacterComponent>() : nullptr;
	const auto* Items = PC ? PC->FindComponentByClass<URPGItemCommandComponent>() : nullptr;
	if (!Request.IsValid() || bServerPending || !IsValid(Pawn) || !IsValid(Seat) || !Seat->HasItemChannel()
		|| !IsRegionCharacter(Seat->GetRecord().CharacterId) || !Items || Items->HasInFlightCommands())
	{
		ClientDungeonEntryHeld(Request, false);
		return;
	}
	// This hold only fences portal and inventory operations. The authenticated
	// backend still has to issue the actual dungeon admission ticket.
	EntryRequest = Request;
	LockServer(*Pawn);
	GetWorld()->GetTimerManager().SetTimer(EntryTimer, this, &ThisClass::ExpireDungeonEntry, 16.f);
	ClientDungeonEntryHeld(Request, true);
}

void URPGRegionTravelComponent::ClientDungeonEntryHeld_Implementation(FGuid Request, bool bAccepted)
{
	if (!Request.IsValid() || EntryRequest != Request) return;
	bEntryHeld = bAccepted;
	auto* PC = Cast<APlayerController>(GetOwner());
	auto* GI = PC ? PC->GetGameInstance() : nullptr;
	const auto* Lobby = GI ? GI->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	auto* Flow = GI ? GI->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	if (bAccepted && HasDungeonEntryPermit() && Lobby && Flow && Lobby->CanEnterDungeonFromRegion(PC)
		&& Flow->ConnectToDungeon(PC, Flow->GetCurrentDungeonSession().ServerAddress)) return;
	ExpireDungeonEntry();
	ShowFailure(NSLOCTEXT("RPGRegionTravel", "CannotLeaveForDungeon", "이동과 거래를 마친 뒤 파티 상태를 확인하고 다시 입장하세요."));
}

void URPGRegionTravelComponent::ServerReleaseDungeonEntry_Implementation(FGuid Request)
{
	if (Request.IsValid() && EntryRequest == Request) ExpireDungeonEntry();
}

void URPGRegionTravelComponent::ExpireDungeonEntry()
{
	GetWorld()->GetTimerManager().ClearTimer(EntryTimer);
	if (!EntryRequest.IsValid()) return;
	if (GetOwner()->HasAuthority()) ReleaseServer();
	else ServerReleaseDungeonEntry(EntryRequest);
	EntryRequest.Invalidate();
	bEntryHeld = false;
	PermitUntil = 0;
}

void URPGRegionTravelComponent::ClientManagedRegionNotice_Implementation(const FText& Message)
{
	if (!FallbackNotice || !FallbackNotice->HasPersistentNotice())
		ShowFailure(Message);
}

void URPGRegionTravelComponent::ClientSetManagedRegionWaiting_Implementation(bool bWaiting)
{
	auto* PC = CastChecked<APlayerController>(GetOwner());
	if (!PC->IsLocalController()) return;
	bManagedRegionWaiting = bWaiting;
	if (bWaiting)
	{
		if (auto* Notice = GetOrCreateFallbackNotice(*PC))
			Notice->ShowPersistentNotice(NSLOCTEXT("RPGRegionTravel", "WaitingForChannel",
				"목적지를 준비하고 있습니다. 첫 입장은 시간이 걸릴 수 있어요. 준비되면 자동으로 이동합니다."));
	}
	else if (FallbackNotice && FallbackNotice->HasPersistentNotice())
	{
		FallbackNotice->ClearNotice();
	}
}

bool URPGRegionTravelComponent::HoldForServerTravel(ACharacter& Character)
{
	const auto* Controller = Cast<APlayerController>(GetOwner());
	if (!Controller || !Controller->HasAuthority() || bServerPending || Controller->GetPawn() != &Character)
		return false;
	LockServer(Character);
	ClientSetManagedRegionWaiting(true);
	return true;
}

void URPGRegionTravelComponent::ReleaseServerTravel()
{
	ReleaseServer();
	ClientSetManagedRegionWaiting(false);
}

void URPGRegionTravelComponent::BeginTransfer(ARPGRegionGate* Source, ACharacter* Character)
{
	auto* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->HasAuthority() || bServerPending || !IsValid(Character) || PC->GetPawn() != Character
		|| !IsValid(Source) || !IsValid(Source->Destination) || !Source->Trigger->IsOverlappingActor(Character))
		return;

	const FName From = LevelName(*Source);
	const FName To = LevelName(*Source->Destination);
	if (From != GetCurrentRegion() || From == To || !IsVisible(GetWorld(), From)
		|| !RequestLevel(GetWorld(), To, true)) return;

	Serial = Serial == MAX_int32 ? 1 : Serial + 1;
	bReady = false;
	SourceGate = Source;
	TargetGate = Source->Destination;
	LockServer(*Character);
	ServerDeadline = GetWorld()->GetRealTimeSeconds() + 30.0;
	GetWorld()->GetTimerManager().SetTimer(ServerTimer, this, &ThisClass::PollServer, 0.05f, true);
	ClientPrepare(Serial, From, To);
}

void URPGRegionTravelComponent::LockServer(ACharacter& Character)
{
	bServerPending = true;
	LockedCharacter = &Character;
	auto* Movement = Character.GetCharacterMovement();
	PreviousMode = Movement->MovementMode;
	PreviousCustomMode = Movement->CustomMovementMode;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	BlockedAbilities = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(&Character);
	if (BlockedAbilities.IsValid()) BlockedAbilities->BlockAbilitiesWithTags(PlayerAbilities());
}

FName URPGRegionTravelComponent::GetCurrentRegion() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC && RegionCharacter.IsValid() && PC->GetPawn() == RegionCharacter.Get() ? CurrentRegion : NAME_None;
}

void URPGRegionTravelComponent::ClientPrepare_Implementation(int32 Id, FName Source, FName Destination)
{
	auto* PC = CastChecked<APlayerController>(GetOwner());
	ReleaseClient();
	if (FallbackNotice)
	{
		FallbackNotice->RemoveFromParent();
		FallbackNotice = nullptr;
	}
	ClientId = Id;
	ClientSource = Source;
	ClientTarget = Destination;
	if (FApp::CanEverRender())
	{
		Screen = CreateWidget<URPGExperienceLoadingScreen>(PC, URPGExperienceLoadingScreen::StaticClass());
		if (Screen)
		{
			Screen->BeginRegionTransfer();
			if (!Screen->AddToPlayerScreen(10000)) Screen = nullptr;
		}
	}
	InputBlock = NewObject<UInputComponent>(PC);
	InputBlock->Priority = MAX_int32;
	InputBlock->bBlockInput = true;
	InputBlock->RegisterComponent();
	PC->PushInputComponent(InputBlock);
	PC->SetIgnoreMoveInput(true);
	RequestLevel(GetWorld(), Destination, true);
	UE_LOG(LogTemp, Verbose, TEXT("Region prepare %s id=%d destination=%s screen=%d"),
		*GetPathName(), Id, *Destination.ToString(), Screen && Screen->IsInViewport());
	GetWorld()->GetTimerManager().SetTimer(ClientTimer, this, &ThisClass::PollClient, 0.05f, true);
}

void URPGRegionTravelComponent::PollClient()
{
	if (ClientPhase == EClientPhase::WaitingForPawn)
	{
		const APawn* Pawn = CastChecked<APlayerController>(GetOwner())->GetPawn();
		if ((!Pawn || FVector::DistSquared(Pawn->GetActorLocation(), ExpectedLocation) >= FMath::Square(150.0))
			&& GetWorld()->GetRealTimeSeconds() < ArrivalDeadline) return;

		UE_LOG(LogTemp, Verbose, TEXT("Region arrival %s id=%d location=%s"),
			*GetPathName(), ClientId, Pawn ? *Pawn->GetActorLocation().ToString() : TEXT("unpossessed"));
		if (GetNetMode() == NM_Client) RequestLevel(GetWorld(), ClientSource, false);
		ClientPhase = EClientPhase::Revealing;
		if (Screen) Screen->RevealRegion();
	}
	if (ClientPhase == EClientPhase::Revealing)
	{
		if (!Screen || Screen->IsRegionRevealed()) ReleaseClient();
	}
	else if (ClientPhase == EClientPhase::Preparing && (!Screen || Screen->IsRegionCovered())
		&& IsVisible(GetWorld(), ClientTarget))
	{
		ClientPhase = EClientPhase::WaitingForServer;
		UE_LOG(LogTemp, Verbose, TEXT("Region ready %s id=%d visible=%s"),
			*GetPathName(), ClientId, *ClientTarget.ToString());
		ServerPrepared(ClientId);
	}
}

void URPGRegionTravelComponent::ServerPrepared_Implementation(int32 Id)
{
	if (bServerPending && Serial == Id) bReady = true;
}

void URPGRegionTravelComponent::PollServer()
{
	auto* PC = CastChecked<APlayerController>(GetOwner());
	ACharacter* Character = LockedCharacter.Get();
	if (!IsValid(Character) || PC->GetPawn() != Character || !SourceGate.IsValid() || !TargetGate.IsValid()
		|| !SourceGate->Trigger->IsOverlappingActor(Character))
	{
		FinishServer(NSLOCTEXT("RPGRegionTravel", "Interrupted", "지역 이동이 중단되었습니다. 이동하려면 통로로 다시 들어가세요."));
		return;
	}
	if (GetWorld()->GetRealTimeSeconds() >= ServerDeadline)
	{
		FinishServer(NSLOCTEXT("RPGRegionTravel", "Timeout", "다음 지역을 준비하는 시간이 초과되었습니다. 통로에서 나왔다가 다시 들어가세요."));
		return;
	}
	if (!bReady || !IsVisible(GetWorld(), LevelName(*TargetGate))) return;

	const UArrowComponent* Arrival = TargetGate->Arrival;
	const bool bMoved = Character->TeleportTo(Arrival->GetComponentLocation(), Arrival->GetComponentRotation());
	if (bMoved)
	{
		RegionCharacter = Character;
		CurrentRegion = LevelName(*TargetGate);
		PC->SetControlRotation(Arrival->GetComponentRotation());
		PC->ClientSetLocation(Character->GetActorLocation(), Arrival->GetComponentRotation());
		Character->ForceNetUpdate();
	}
	FinishServer(bMoved ? FText::GetEmpty() : NSLOCTEXT("RPGRegionTravel", "Blocked", "도착 지점에 자리가 없습니다. 잠시 후 통로로 다시 들어가세요."));
}

void URPGRegionTravelComponent::FinishServer(const FText& FailureReason)
{
	const FVector Location = LockedCharacter.IsValid() ? LockedCharacter->GetActorLocation() : FVector::ZeroVector;
	UE_LOG(LogTemp, Display, TEXT("Region travel %s id=%d %s -> %s committed=%d"),
		*GetNameSafe(GetOwner()), Serial, *GetNameSafe(SourceGate.Get()), *GetNameSafe(TargetGate.Get()), FailureReason.IsEmpty());
	ReleaseServer();
	ClientFinish(Serial, FailureReason, Location);
}

void URPGRegionTravelComponent::ReleaseServer()
{
	if (!bServerPending) return;
	bServerPending = false;
	GetWorld()->GetTimerManager().ClearTimer(ServerTimer);
	if (BlockedAbilities.IsValid()) BlockedAbilities->UnBlockAbilitiesWithTags(PlayerAbilities());
	if (LockedCharacter.IsValid())
	{
		auto* Movement = LockedCharacter->GetCharacterMovement();
		if (Movement->MovementMode == MOVE_None)
			Movement->SetMovementMode(PreviousMode, PreviousCustomMode);
	}
	BlockedAbilities.Reset();
	LockedCharacter.Reset();
}

void URPGRegionTravelComponent::ClientFinish_Implementation(int32 Id, const FText& FailureReason, FVector Location)
{
	if (ClientId != Id) return;
	if (!FailureReason.IsEmpty())
	{
		if (GetNetMode() == NM_Client) RequestLevel(GetWorld(), ClientTarget, false);
		ReleaseClient();
		ShowFailure(FailureReason);
		return;
	}
	ClientPhase = EClientPhase::WaitingForPawn;
	ExpectedLocation = Location;
	ArrivalDeadline = GetWorld()->GetRealTimeSeconds() + 5.0;
}

void URPGRegionTravelComponent::ShowFailure(const FText& FailureReason)
{
	auto* PC = CastChecked<APlayerController>(GetOwner());
	if (!PC->IsLocalController()) return;
	const APawn* Pawn = PC->GetPawn();
	auto* UI = Pawn ? Pawn->FindComponentByClass<UPlayerUIComponent>() : nullptr;
	if (UI && UI->OnNoticeTextChanged.IsBound())
	{
		UI->OnNoticeTextChanged.Broadcast(FailureReason);
		return;
	}
	if (auto* Notice = GetOrCreateFallbackNotice(*PC))
		Notice->ShowNotice(FailureReason);
}

URPGPlayerNoticeWidget* URPGRegionTravelComponent::GetOrCreateFallbackNotice(APlayerController& Controller)
{
	if (!FallbackNotice)
	{
		FallbackNotice = CreateWidget<URPGPlayerNoticeWidget>(&Controller, URPGPlayerNoticeWidget::StaticClass());
		if (!FallbackNotice) return nullptr;
		FallbackNotice->UseManualNotices();
		FallbackNotice->AddToPlayerScreen(100);
		FallbackNotice->SetAnchorsInViewport(FAnchors(0.5f, 0.15f));
		FallbackNotice->SetAlignmentInViewport(FVector2D(0.5f, 0.f));
	}
	return FallbackNotice;
}

void URPGRegionTravelComponent::ReleaseClient()
{
	if (ClientId == 0) return;
	auto* PC = CastChecked<APlayerController>(GetOwner());
	GetWorld()->GetTimerManager().ClearTimer(ClientTimer);
	if (Screen) Screen->RemoveFromParent();
	if (InputBlock)
	{
		PC->PopInputComponent(InputBlock);
		InputBlock->DestroyComponent();
	}
	PC->SetIgnoreMoveInput(false);
	InputBlock = nullptr;
	Screen = nullptr;
	ClientId = 0;
	ClientPhase = EClientPhase::Preparing;
}

void URPGRegionTravelComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorld()->GetTimerManager().ClearTimer(EntryTimer);
	ReleaseServer();
	ReleaseClient();
	if (FallbackNotice) FallbackNotice->RemoveFromParent();
	Super::EndPlay(Reason);
}
