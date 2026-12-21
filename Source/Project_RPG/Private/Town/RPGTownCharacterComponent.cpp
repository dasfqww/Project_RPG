#include "Town/RPGTownCharacterComponent.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Item/Backend/RPGItemBackendJsonCodec.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RegionTravel/RPGRegionTravelComponent.h"
#include "TimerManager.h"

bool URPGTownCharacterComponent::SubmitItems(const FRPGItemRepositoryCommitRequest& Request,
	FRPGItemBackendCommitCompletion Completion)
{
	FRPGItemBackendCommitResult Local;
	Local.RequestId = Request.RequestId;
	Local.Operation = Request.Operation;
	Local.Actor = Request.Actor;
	Local.CommandFingerprint = Request.CommandFingerprint;
	Local.Status = ERPGItemBackendStatus::ValidationFailed;
	const auto* PC = Cast<APlayerController>(GetOwner());
	const auto* Travel = PC ? PC->FindComponentByClass<URPGRegionTravelComponent>() : nullptr;
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	FString Json;
	if (!IsRegistered() || !PC || !PC->HasAuthority() || !Travel || Travel->IsServerTravelPending()
		|| !HasItemChannel() || OnReceipt || Request.Actor.Type != ERPGItemOwnerType::Character
		|| Request.Actor.OwnerId != Record.CharacterId || !Files.FileExists(*ActivePath)
		|| !FRPGItemBackendJsonCodec::SerializeCommitRequest(Request, Json))
	{
		Completion(MoveTemp(Local));
		return false;
	}

	// Only one request per claimed ticket. After a timeout, keep waiting for the
	// original receipt even if the pool has already removed the submission.
	if (Pending.RequestId.IsValid())
	{
		if (Pending.RequestId != Request.RequestId || Pending.CommandFingerprint != Request.CommandFingerprint
			|| Pending.Operation != Request.Operation)
		{
			Completion(MoveTemp(Local));
			return false;
		}
	}
	else
	{
		const FString Writing = FPaths::ChangeExtension(ActivePath, TEXT("itemwriting"));
		const FString Submit = FPaths::ChangeExtension(ActivePath, TEXT("items"));
		if (Files.FileExists(*Submit) || Files.FileExists(*FPaths::ChangeExtension(ActivePath, TEXT("receipt")))
			|| !FFileHelper::SaveStringToFile(Json, *Writing, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
			|| !Files.MoveFile(*Submit, *Writing))
		{
			Files.DeleteFile(*Writing);
			Completion(MoveTemp(Local));
			return false;
		}
		Pending = MoveTemp(Local);
	}
	OnReceipt = MoveTemp(Completion);
	ReceiptDeadline = FPlatformTime::Seconds() + 15.0;
	GetWorld()->GetTimerManager().SetTimer(ItemTimer, this, &ThisClass::PollItems, 0.1f, true);
	return true;
}

void URPGTownCharacterComponent::PollItems()
{
	auto& Files = FPlatformFileManager::Get().GetPlatformFile();
	const FString Path = FPaths::ChangeExtension(ActivePath, TEXT("receipt"));
	const int64 Size = Files.FileSize(*Path);
	FRPGItemBackendCommitResult Result = Pending;
	FString Body;
	if (Size > 0 && Size <= 2 * 1024 * 1024 && FFileHelper::LoadFileToString(Body, *Path)
		&& Files.DeleteFile(*Path))
	{
		if (Body != TEXT("invalid") && !FRPGItemBackendJsonCodec::DeserializeCommitResponse(Body, Result))
			Result.Status = ERPGItemBackendStatus::ProtocolError;
		Pending = {};
	}
	else
	{
		if (FPlatformTime::Seconds() < ReceiptDeadline) return;
		Result.Status = ERPGItemBackendStatus::TransportError;
		Result.bCommitOutcomeUncertain = true;
	}
	GetWorld()->GetTimerManager().ClearTimer(ItemTimer);
	auto Complete = MoveTemp(OnReceipt);
	Complete(MoveTemp(Result));
}
