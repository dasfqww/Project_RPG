#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RPGPlayerPalette.generated.h"

class UPrimitiveComponent;

/** Fixed palette indices. The first entry always preserves the authored material. */
struct FRPGPlayerColors
{
	static constexpr int32 ChoiceCount = 6;
	uint8 Skin = 0;
	uint8 Hair = 0;
	uint8 Cloth = 0;

	bool IsValid() const;
	uint16 Pack() const;
	static bool TryUnpack(int32 Code, FRPGPlayerColors& Out);
	void ApplyTo(UPrimitiveComponent& Mesh) const;
};

/** Appearance data belongs to the pawn. No asset paths or arbitrary material values cross the network. */
UCLASS()
class URPGPlayerPalette final : public UActorComponent
{
	GENERATED_BODY()

public:
	URPGPlayerPalette();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void RestoreLocalColors();
	FRPGPlayerColors GetColors() const;
	void SelectColors(const FRPGPlayerColors& Colors);

private:
	UPROPERTY(ReplicatedUsing=RefreshColors)
	uint16 ColorCode = 0;

	UFUNCTION()
	void RefreshColors();

	UFUNCTION(Server, Reliable)
	void ServerSelectColors(uint16 Code);

	FString PreferenceKey() const;
};
