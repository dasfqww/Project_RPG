#pragma once

#include "Character/RPGPlayerPalette.h"

class USkeletalMeshComponent;

/** Local character preferences shared by the roster, studio and playable pawn. */
struct FRPGPlayerLook
{
	FRPGPlayerColors Colors;
	uint8 Face = 1;

	static bool ReadFace(const FString& Key, uint8& Out);
	static bool ReadColors(const FString& Key, FRPGPlayerColors& Out);
	static void WriteFace(const FString& Key, uint8 Index);
	static void WriteColors(const FString& Key, const FRPGPlayerColors& Value);

	static FRPGPlayerLook Load(const FGuid& CharacterId);
	bool Save(const FGuid& CharacterId) const;
	void ApplyTo(USkeletalMeshComponent& Mesh, const FString& ClassId) const;
};
