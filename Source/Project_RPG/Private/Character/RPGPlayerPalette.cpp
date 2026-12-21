#include "Character/RPGPlayerPalette.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Character.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/UnrealNetwork.h"
#include "Online/RPGDungeonSessionSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGPlayerPalette)

namespace
{
	constexpr TCHAR ColorSection[] = TEXT("ProjectRPG.PlayerColors");

	// Linear multipliers over the authored texture and vertex colors.
	const FVector3f SkinTints[] = {
		{1, 1, 1}, {1.19f, 1.17f, 1.16f}, {1.04f, .81f, .65f},
		{.77f, .56f, .42f}, {.48f, .30f, .23f}, {.26f, .16f, .14f}
	};
	const FVector3f HairTints[] = {
		{1, 1, 1}, {.37f, .43f, .55f}, {3.8f, 1.7f, .95f},
		{6.6f, 2.1f, 1.4f}, {9.f, 7.2f, 4.1f}, {6.f, 8.6f, 12.f}
	};
	const FVector3f ClothTints[] = {
		{1, 1, 1}, {.36f, .4f, .5f}, {2.5f, .58f, .48f},
		{.46f, 1.75f, 1.1f}, {.65f, 1.1f, 2.8f}, {2.5f, 1.8f, .7f}
	};
	static_assert(UE_ARRAY_COUNT(SkinTints) == FRPGPlayerColors::ChoiceCount &&
		UE_ARRAY_COUNT(HairTints) == FRPGPlayerColors::ChoiceCount &&
		UE_ARRAY_COUNT(ClothTints) == FRPGPlayerColors::ChoiceCount);
}

bool FRPGPlayerColors::IsValid() const
{
	return Skin < ChoiceCount && Hair < ChoiceCount && Cloth < ChoiceCount;
}

uint16 FRPGPlayerColors::Pack() const
{
	return Skin | (Hair << 4) | (Cloth << 8);
}

bool FRPGPlayerColors::TryUnpack(int32 Code, FRPGPlayerColors& Out)
{
	if (Code < 0 || Code > 0xfff) return false;
	const FRPGPlayerColors Colors{uint8(Code & 15), uint8((Code >> 4) & 15), uint8(Code >> 8)};
	if (!Colors.IsValid()) return false;
	Out = Colors;
	return true;
}

void FRPGPlayerColors::ApplyTo(UPrimitiveComponent& Mesh) const
{
	if (!IsValid()) return;
	// These offsets survive the asynchronous Manny -> PlayerBaseB swap.
	// A missing/zero primitive data buffer gives the original base color.
	Mesh.SetCustomPrimitiveDataVector3f(0, SkinTints[Skin] - FVector3f::OneVector);
	Mesh.SetCustomPrimitiveDataVector3f(4, HairTints[Hair] - FVector3f::OneVector);
	Mesh.SetCustomPrimitiveDataVector3f(8, ClothTints[Cloth] - FVector3f::OneVector);
}

URPGPlayerPalette::URPGPlayerPalette()
{
	SetIsReplicatedByDefault(true);
}

void URPGPlayerPalette::BeginPlay()
{
	Super::BeginPlay();
	RestoreLocalColors();
}

void URPGPlayerPalette::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(URPGPlayerPalette, ColorCode);
}

FString URPGPlayerPalette::PreferenceKey() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled() || !Character->IsPlayerControlled()) return {};
	auto* Instance = Character->GetGameInstance();
	auto* Session = Instance ? Instance->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
	FGuid Id;
	if (Session && FGuid::Parse(Session->GetSelectedCharacterId(), Id) && Id.IsValid())
		return Id.ToString(EGuidFormats::Digits);
	return GetNetMode() == NM_Standalone ? FString(TEXT("Local")) : FString();
}

void URPGPlayerPalette::RestoreLocalColors()
{
	const FString Key = PreferenceKey();
	int32 Saved = 0;
	FRPGPlayerColors Colors;
	if (GConfig && !Key.IsEmpty() && GConfig->GetInt(ColorSection, *Key, Saved, GGameUserSettingsIni) &&
		FRPGPlayerColors::TryUnpack(Saved, Colors) && Saved != ColorCode)
		ServerSelectColors(Colors.Pack());
}

void URPGPlayerPalette::SelectColors(const FRPGPlayerColors& Colors)
{
	const auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled() || !Character->IsPlayerControlled() || !Colors.IsValid()) return;
	ServerSelectColors(Colors.Pack());
	const FString Key = PreferenceKey();
	if (GConfig && !Key.IsEmpty())
	{
		GConfig->SetInt(ColorSection, *Key, Colors.Pack(), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void URPGPlayerPalette::ServerSelectColors_Implementation(uint16 Code)
{
	FRPGPlayerColors Colors;
	if (ColorCode == Code || !FRPGPlayerColors::TryUnpack(Code, Colors)) return;
	ColorCode = Code;
	RefreshColors();
	GetOwner()->ForceNetUpdate();
}

FRPGPlayerColors URPGPlayerPalette::GetColors() const
{
	FRPGPlayerColors Colors;
	FRPGPlayerColors::TryUnpack(ColorCode, Colors);
	return Colors;
}

void URPGPlayerPalette::RefreshColors()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const auto* Character = Cast<ACharacter>(GetOwner());
	if (Character && Character->GetMesh()) GetColors().ApplyTo(*Character->GetMesh());
}
