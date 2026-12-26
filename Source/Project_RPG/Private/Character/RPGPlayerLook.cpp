#include "Character/RPGPlayerLook.h"

#include "Character/RPGPlayerAppearance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/ConfigCacheIni.h"
#include "Settings/RPGGameUserSettings.h"

namespace
{
	constexpr TCHAR FaceSection[] = TEXT("ProjectRPG.PlayerFaces");
	constexpr TCHAR ColorSection[] = TEXT("ProjectRPG.PlayerColors");

	bool PrepareSave()
	{
		URPGGameUserSettings* Settings = URPGGameUserSettings::GetRPGGameUserSettings();
		return Settings && Settings->PrepareCharacterPreferenceSave();
	}
}

bool FRPGPlayerLook::ReadFace(const FString& Key, uint8& Out)
{
	int32 Index = 0;
	if (!GConfig || Key.IsEmpty() || !GConfig->GetInt(FaceSection, *Key, Index, GGameUserSettingsIni)
		|| Index < 0 || Index >= URPGPlayerAppearance::FaceCount) return false;
	Out = static_cast<uint8>(Index);
	return true;
}

bool FRPGPlayerLook::ReadColors(const FString& Key, FRPGPlayerColors& Out)
{
	int32 Code = 0;
	return GConfig && !Key.IsEmpty() && GConfig->GetInt(ColorSection, *Key, Code, GGameUserSettingsIni)
		&& FRPGPlayerColors::TryUnpack(Code, Out);
}

void FRPGPlayerLook::WriteFace(const FString& Key, uint8 Index)
{
	if (Key.IsEmpty() || Index >= URPGPlayerAppearance::FaceCount || !PrepareSave()) return;
	GConfig->SetInt(FaceSection, *Key, Index, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FRPGPlayerLook::WriteColors(const FString& Key, const FRPGPlayerColors& Value)
{
	if (Key.IsEmpty() || !Value.IsValid() || !PrepareSave()) return;
	GConfig->SetInt(ColorSection, *Key, Value.Pack(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FRPGPlayerLook FRPGPlayerLook::Load(const FGuid& CharacterId)
{
	FRPGPlayerLook Look;
	if (CharacterId.IsValid())
	{
		const FString Key = CharacterId.ToString(EGuidFormats::Digits);
		ReadFace(Key, Look.Face);
		ReadColors(Key, Look.Colors);
	}
	return Look;
}

bool FRPGPlayerLook::Save(const FGuid& CharacterId) const
{
	if (!CharacterId.IsValid() || Face >= URPGPlayerAppearance::FaceCount || !Colors.IsValid() || !PrepareSave()) return false;
	const FString Key = CharacterId.ToString(EGuidFormats::Digits);
	GConfig->SetInt(FaceSection, *Key, Face, GGameUserSettingsIni);
	GConfig->SetInt(ColorSection, *Key, Colors.Pack(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	return true;
}

void FRPGPlayerLook::ApplyTo(USkeletalMeshComponent& Mesh, const FString& ClassId) const
{
	Mesh.SetMorphTarget(TEXT("Body_Warrior"), ClassId == TEXT("RPGPlayerClassDefinition:GreatSwordWarrior") ? 1.f : 0.f);
	URPGPlayerAppearance::ApplyFace(Mesh, Face);
	Colors.ApplyTo(Mesh);
}
