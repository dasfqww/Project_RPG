#pragma once

#include "Components/ActorComponent.h"
#include "Item/Persistence/RPGItemRecord.h"
#include "Progression/RPGCharacterProgressionSnapshot.h"
#include "RPGTownCharacterComponent.generated.h"

/** Server-only context of one claimed channel seat. Never a dungeon credential. */
UCLASS(Transient)
class URPGTownCharacterComponent final : public UActorComponent
{
	GENERATED_BODY()
public:
	static bool Decode(const FString& Body, const FString& PlatformId, bool bRequireSteam,
		FString& OutName, FString& OutSteamId, FRPGCharacterProgressionSnapshot& OutRecord,
		TArray<FRPGItemRecord>& OutItems);

	const FString& GetSteamId() const { return SteamId; }
	const FRPGCharacterProgressionSnapshot& GetRecord() const { return Record; }

private:
	friend struct FRPGTownChannelHost;
	FString SteamId;
	FRPGCharacterProgressionSnapshot Record;
};
