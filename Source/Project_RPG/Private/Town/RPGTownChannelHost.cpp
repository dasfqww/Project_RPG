#include "Town/RPGTownChannelHost.h"
#include "Town/RPGTownCharacterComponent.h"
#include "Component/RPGInventoryProjectionComponent.h"
#include "Component/RPGItemCommandComponent.h"
#include "Item/Backend/RPGItemBackendJsonCodec.h"
#include "Item/Equipment/RPGEquipmentProgressionRules.h"
#include "Item/Policy/RPGItemInventoryPolicy.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Gwangchon/GwangchonCart.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Manager/HttpWebManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RegionTravel/RPGRegionGate.h"
#include "RegionTravel/RPGRegionTravelComponent.h"

namespace RPGTownSeat
{
	constexpr int32 MaxBytes = 2 * 1024 * 1024;
	constexpr int32 MaxItems = 500;

	bool IsPending(const FString& Path)
	{
		if (Path.IsEmpty()) return false;
		// TownChannelPool stamps pending seats when the listener becomes ready.
		// Enforce the same deadline here even if its periodic cleanup is delayed.
		const FDateTime Issued = FPlatformFileManager::Get().GetPlatformFile().GetTimeStamp(*Path);
		return Issued != FDateTime::MinValue() && FDateTime::UtcNow() - Issued < FTimespan::FromSeconds(90);
	}

	bool ReadItems(const FJsonObject& Root, const FString& CharacterId, TArray<FRPGItemRecord>& OutItems)
	{
		const TSharedPtr<FJsonObject>* Payload = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Root.TryGetObjectField(TEXT("items"), Payload) || !Payload || !Payload->IsValid()
			|| !(*Payload)->TryGetArrayField(TEXT("items"), Values) || !Values || Values->Num() > MaxItems) return false;
		FString Json;
		TArray<FRPGItemRecord> Records;
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
		// The existing V2 decoder validates the shape and unique instance IDs across all containers.
		if (!FJsonSerializer::Serialize(Payload->ToSharedRef(), Writer)
			|| !FRPGItemBackendJsonCodec::DeserializeLoadResponse(Json, Records)) return false;

		TSet<FRPGItemLocation> Occupied;
		for (const auto& Item : Records)
		{
			const auto& Location = Item.GetLocation();
			if (!Item.IsActive() || Item.GetRevision() < 1 || Item.GetOwner().Type != ERPGItemOwnerType::Character
				|| !Item.GetOwner().OwnerId.Equals(CharacterId, ESearchCase::CaseSensitive)
				|| Occupied.Contains(Location)) return false;
			Occupied.Add(Location);
			if (Location.ContainerType == ERPGItemContainerType::Equipment)
			{
				if (!Location.ContainerId.Equals(CharacterId, ESearchCase::CaseSensitive)
					|| Location.SlotIndex >= static_cast<int32>(EEquipmentSlotType::Count)
					|| Item.GetQuantity() != 1) return false;
				// Legacy gear has no growth contribution, but still needs a matching equipment snapshot.
				const auto& Definition = Item.GetDefinitionId();
				if (Item.GetDefinitionVersion() != 1 && Definition.PrimaryAssetType == FPrimaryAssetType(TEXT("RPGItemDefinition"))
					&& RPGEquipmentProgression::FindRecipe(Definition.PrimaryAssetName.ToString())) return false;
				FRPGEquipmentProgressionContribution Contribution;
				if (!RPGEquipmentProgression::TryCalculate(Item.GetDefinitionId(), Item.GetDefinitionVersion(),
					static_cast<EEquipmentSlotType>(Location.SlotIndex), Item.GetState().GetEquipmentProgression(), Contribution)) return false;
			}
			if (Location.ContainerType == ERPGItemContainerType::Inventory
				&& (!Location.ContainerId.Equals(CharacterId, ESearchCase::CaseSensitive)
					|| Location.SlotIndex >= RPGItemInventoryPolicy::SlotCapacity)) return false;
		}
		OutItems = MoveTemp(Records);
		return true;
	}
}

TSharedPtr<FRPGTownChannelHost> FRPGTownChannelHost::Start(UWorld& World)
{
	const FString Map = World.GetOutermost()->GetName();
	const bool bIsField = Map == TEXT("/Game/Maps/RegionTravel/L_PortalField");
	if (World.GetNetMode() != NM_DedicatedServer ||
		(!bIsField && Map != TEXT("/Game/Maps/RegionTravel/L_Town") && Map != TEXT("/Game/Maps/L_Bellmarket") && Map != TEXT("/Game/Maps/L_Crownward")) ||
		!FParse::Param(FCommandLine::Get(), TEXT("RPGManagedTown"))) return {};

	auto Host = MakeShared<FRPGTownChannelHost>();
	Host->bField = bIsField;
	const FString Directory = FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_RPG_TOWN_DIRECTORY"));
	Host->Directory = Directory;
	int32 Port = 0;
	auto* Driver = World.GetNetDriver();
	if (!FPaths::IsRelative(Directory) && FPaths::FileExists(Directory / TEXT("owner")) &&
		FParse::Value(FCommandLine::Get(), TEXT("port="), Port) && Driver &&
		Driver->LowLevelGetNetworkNumber().EndsWith(FString::Printf(TEXT(":%d"), Port))) return Host;

	FPlatformMisc::RequestExit(false);
	return {};
}

FString FRPGTownChannelHost::PendingPath(const FString& Options) const
{
	FGuid Ticket;
	if (!FGuid::ParseExact(UGameplayStatics::ParseOption(Options, TEXT("JoinTicket")),
		EGuidFormats::DigitsWithHyphens, Ticket)) return {};
	return Directory / (Ticket.ToString(EGuidFormats::Digits).ToLower() + TEXT(".pending"));
}

bool FRPGTownChannelHost::HasReservation(const FString& Options) const
{
	return RPGTownSeat::IsPending(PendingPath(Options));
}

bool URPGTownCharacterComponent::Decode(const FString& Body, const FString& PlatformId, bool bRequireSteam,
	FString& OutName, FString& OutSteamId, FRPGCharacterProgressionSnapshot& OutRecord, TArray<FRPGItemRecord>& OutItems)
{
	OutItems.Reset();
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Progression = nullptr;
	FString CharacterId, SnapshotBody, Error;
	if (Body.Len() > RPGTownSeat::MaxBytes || FTCHARToUTF8(*Body).Length() > RPGTownSeat::MaxBytes
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Root, FJsonSerializer::EFlags::StoreNumbersAsStrings)
		|| !Root || !Root->TryGetStringField(TEXT("steamId"), OutSteamId) || OutSteamId.IsEmpty()
		|| OutSteamId.Len() > 20 || (bRequireSteam && OutSteamId != PlatformId)
		|| !Root->TryGetStringField(TEXT("name"), OutName) || OutName.IsEmpty() || OutName.Len() > 128
		|| !Root->TryGetStringField(TEXT("characterId"), CharacterId)
		|| !Root->TryGetObjectField(TEXT("progression"), Progression) || !Progression || !Progression->IsValid())
		return false;
	for (const TCHAR C : OutSteamId)
		if (C < TEXT('0') || C > TEXT('9')) return false;
	const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&SnapshotBody);
	return FJsonSerializer::Serialize(Progression->ToSharedRef(), Writer)
		&& FRPGCharacterProgressionSnapshotCodec::Decode(SnapshotBody, CharacterId, OutRecord, Error)
		&& RPGTownSeat::ReadItems(*Root, OutRecord.CharacterId, OutItems);
}

bool FRPGTownChannelHost::Claim(AController& Controller, const FString& Options, const FString& PlatformId, FString& OutName)
{
	const FString Pending = PendingPath(Options);
	FString Identity, SteamId;
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	auto* Projection = Controller.FindComponentByClass<URPGInventoryProjectionComponent>();
	if (!Controller.HasAuthority() || Controller.FindComponentByClass<URPGTownCharacterComponent>()
		|| !IsValid(Projection) || Pending.IsEmpty()) return false;
	const int64 PendingBytes = Files.FileSize(*Pending);
	// Transfers append a line marker outside the bounded UTF-8 JSON document.
	if (PendingBytes <= 0 || PendingBytes > RPGTownSeat::MaxBytes + 7
		|| !FFileHelper::LoadFileToString(Identity, *Pending)) return false;
	const bool bRegionArrival = Identity.RemoveFromEnd(TEXT("\nregion"), ESearchCase::CaseSensitive);
	bool bRequireSteam = true;
#if !UE_BUILD_SHIPPING
	bRequireSteam = !FParse::Param(FCommandLine::Get(), TEXT("nosteam"));
#endif
	FRPGCharacterProgressionSnapshot Record;
	TArray<FRPGItemRecord> Items;
	if (!URPGTownCharacterComponent::Decode(Identity, PlatformId, bRequireSteam, OutName, SteamId, Record, Items)) return false;
	const FString Claimed = FPaths::ChangeExtension(Pending, TEXT("active"));
	if (!RPGTownSeat::IsPending(Pending) || !Files.MoveFile(*Claimed, *Pending)) return false;
	auto* Seat = NewObject<URPGTownCharacterComponent>(&Controller);
	Seat->ActivePath = Claimed;
	Seat->SteamId = MoveTemp(SteamId);
	Seat->Record = MoveTemp(Record);
	Seat->RegisterComponent();
	if (!Seat->IsRegistered() || !Projection->InitializeTownItems(Items))
	{
		Seat->DestroyComponent();
		Files.DeleteFile(*Claimed);
		return false;
	}
	if (auto* Travel = Controller.FindComponentByClass<URPGRegionTravelComponent>())
		FGuid::Parse(Seat->GetRecord().CharacterId, Travel->RegionCharacterId);
	Active.Add(&Controller, Claimed);
	if (bRegionArrival && !bField) TownArrivals.Add(&Controller);
	return true;
}

void FRPGTownChannelHost::Release(AController* Controller)
{
	if (IsValid(Controller))
		if (auto* Seat = Controller->FindComponentByClass<URPGTownCharacterComponent>()) Seat->DestroyComponent();
	TownArrivals.Remove(Controller);
	if (auto* Player = Cast<APlayerController>(Controller))
	{
		FTransfer Transfer;
		if (Transfers.RemoveAndCopyValue(Player, Transfer))
		{
			auto& Files = FPlatformFileManager::Get().GetPlatformFile();
			Files.DeleteFile(*Transfer.RequestPath);
			Files.DeleteFile(*Transfer.ReplyPath);
		}
	}
	FString Claimed;
	if (Active.RemoveAndCopyValue(Controller, Claimed))
	{
		ClearWalkingPeer(Claimed);
		FPlatformFileManager::Get().GetPlatformFile().DeleteFile(*Claimed);
	}
}

void FRPGTownChannelHost::ClearWalkingPeer(const FString& Seat)
{
	FString Partner;
	if (!WalkingPeers.RemoveAndCopyValue(Seat, Partner)) return;
	WalkingPeers.Remove(Partner);
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	Files.DeleteFile(*FPaths::ChangeExtension(Seat, TEXT("walking")));
	Files.DeleteFile(*FPaths::ChangeExtension(Partner, TEXT("walking")));
}

void FRPGTownChannelHost::RefreshWalkingPeers()
{
	// Publish only an ephemeral match for discovery. An invitation and a
	// separate acceptance are still required to join the dungeon session.
	for (const auto& Entry : Active)
	{
		auto* Player = Cast<APlayerController>(Entry.Key.Get());
		auto* Other = AGwangchonCart::FindWalkingPeer(Player);
		const FString* Partner = IsValid(Other) && Other != Player ? Active.Find(Other) : nullptr;
		const FString& Seat = Entry.Value;
		if (!Partner || Transfers.Contains(Player) || Transfers.Contains(Other))
		{
			ClearWalkingPeer(Seat);
			continue;
		}
		if (const FString* Known = WalkingPeers.Find(Seat); Known && *Known == *Partner) continue;
		ClearWalkingPeer(Seat);
		ClearWalkingPeer(*Partner);
		const FString Match = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const auto Write = [&Match](const FString& Path)
		{
			return FFileHelper::SaveStringToFile(Match, *FPaths::ChangeExtension(Path, TEXT("walking")),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		};
		WalkingPeers.Add(Seat, *Partner);
		WalkingPeers.Add(*Partner, Seat);
		if (!Write(Seat) || !Write(*Partner)) ClearWalkingPeer(Seat);
	}
}

bool FRPGTownChannelHost::TakeTownArrival(AController* Controller, FTransform& OutArrival)
{
	if (TownArrivals.Remove(Controller) == 0 || !IsValid(Controller)) return false;
	for (TActorIterator<ARPGRegionGate> Gate(Controller->GetWorld()); Gate; ++Gate)
	{
		if (Gate->RegionLevel.IsNull() && IsValid(Gate->Destination) && !Gate->Destination->RegionLevel.IsNull())
		{
			OutArrival = Gate->Arrival->GetComponentTransform();
			return true;
		}
	}
	return false;
}

void FRPGTownChannelHost::BeginTransfer(APlayerController& Controller, ARPGRegionGate& Gate)
{
	const FString* Seat = Active.Find(&Controller);
	auto* Pawn = Cast<ACharacter>(Controller.GetPawn());
	auto* Travel = Controller.FindComponentByClass<URPGRegionTravelComponent>();
	const bool bPortal = bField
		? !Gate.StandaloneDestinationMap.IsNull()
		: Gate.RegionLevel.IsNull() && IsValid(Gate.Destination) && !Gate.Destination->RegionLevel.IsNull();
	if (!Seat || !bPortal || !IsValid(Pawn) || !Gate.Trigger->IsOverlappingActor(Pawn) || !Travel ||
		Transfers.Contains(&Controller)) return;
	const auto* Commands = Controller.FindComponentByClass<URPGItemCommandComponent>();
	if (Commands && Commands->HasInFlightCommands())
	{
		Travel->ClientManagedRegionNotice(NSLOCTEXT("RPGRegionTravel", "ItemsPending", "장비와 가방 변경이 끝나면 통로에 다시 들어가 주세요."));
		return;
	}
	if (!Travel->HoldForServerTravel(*Pawn)) return;

	const FString Nonce = FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
	const FString Request = FPaths::ChangeExtension(*Seat, TEXT("travel"));
	const FString Writing = FPaths::ChangeExtension(*Seat, TEXT("writing"));
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	if (!FFileHelper::SaveStringToFile(Nonce, *Writing, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
		!Files.MoveFile(*Request, *Writing))
	{
		Files.DeleteFile(*Writing);
		Travel->ReleaseServerTravel();
		Travel->ClientManagedRegionNotice(NSLOCTEXT("RPGRegionTravel", "CannotRequest", "지역 이동을 요청할 수 없습니다. 통로로 다시 들어가 주세요."));
		return;
	}
	Transfers.Add(&Controller, { &Gate, Pawn, Request, Directory / (Nonce + TEXT(".arrival")),
		FPlatformTime::Seconds() + (WITH_EDITOR ? 260.0 : 140.0) });
}

void FRPGTownChannelHost::PollTransfers()
{
	const double Now = FPlatformTime::Seconds();
	if (bField && Active.Num() >= 2 && Now >= NextWalkingCheck)
	{
		NextWalkingCheck = Now + 1.;
		RefreshWalkingPeers();
	}
	if (Transfers.IsEmpty() || Now < NextTransferCheck) return;
	NextTransferCheck = Now + 0.1;
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	for (auto It = Transfers.CreateIterator(); It; ++It)
	{
		auto& Transfer = It.Value();
		if (Transfer.bDeparting && Now < Transfer.Deadline) continue;
		APlayerController* Controller = It.Key().Get();
		const bool bOnPortal = Controller && Transfer.Pawn.IsValid() && Controller->GetPawn() == Transfer.Pawn.Get() &&
			Transfer.Gate.IsValid() && Transfer.Gate->Trigger->IsOverlappingActor(Transfer.Pawn.Get());
		FString Result;
		if (bOnPortal && Now < Transfer.Deadline && !FFileHelper::LoadFileToString(Result, *Transfer.ReplyPath))
			continue;

		FString Address, Ticket;
		FGuid Parsed;
		if (bOnPortal && Result.Split(TEXT("\n"), &Address, &Ticket) &&
			FGuid::ParseExact(Ticket, EGuidFormats::DigitsWithHyphens, Parsed) &&
			UHttpWebManager::ConnectWithJoinTicket(Controller, Address, Ticket))
		{
			Transfer.bDeparting = true;
			Transfer.Deadline = Now + 20.0;
			Files.DeleteFile(*Transfer.RequestPath);
			Files.DeleteFile(*Transfer.ReplyPath);
			continue;
		}
		Files.DeleteFile(*Transfer.RequestPath);
		Files.DeleteFile(*Transfer.ReplyPath);
		if (Controller)
		{
			if (auto* Travel = Controller->FindComponentByClass<URPGRegionTravelComponent>())
			{
				Travel->ReleaseServerTravel();
				Travel->ClientManagedRegionNotice(bOnPortal
					? NSLOCTEXT("RPGRegionTravel", "ChannelUnavailable", "목적지 서버에 입장할 수 없습니다. 잠시 후 다시 시도해 주세요.")
					: NSLOCTEXT("RPGRegionTravel", "LeftChannelPortal", "지역 이동이 취소되었습니다. 통로로 다시 들어가 주세요."));
			}
		}
		It.RemoveCurrent();
	}
}

void FRPGTownChannelHost::CheckOwner()
{
	if (!bPublishedReady)
	{
		// BeginPlay can run before the engine can tick its listener and accept connections.
		if (!GEngine || !GEngine->IsInitialized()) return;
		bPublishedReady = FFileHelper::SaveStringToFile(TEXT("ready"), *(Directory / TEXT("ready")));
		if (!bPublishedReady)
		{
			FPlatformMisc::RequestExit(false);
			return;
		}
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextOwnerCheck) return;
	NextOwnerCheck = Now + 5;
	const auto Heartbeat = FPlatformFileManager::Get().GetPlatformFile().GetTimeStamp(*(Directory / TEXT("owner")));
	if ((FDateTime::UtcNow() - Heartbeat).GetTotalSeconds() > 30)
		FPlatformMisc::RequestExit(false);
}
