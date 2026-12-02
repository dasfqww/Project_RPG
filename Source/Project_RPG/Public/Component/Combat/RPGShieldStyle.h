#pragma once

#include "CoreMinimal.h"
#include "RPGShieldStyle.generated.h"

UENUM(BlueprintType)
enum class ERPGShieldStyle : uint8
{
	Arcane,
	Holy
};

/** Public cosmetic state. The shield amount and expiry stay owner-only. */
USTRUCT()
struct FRPGShieldAppearance
{
	GENERATED_BODY()

	UPROPERTY() bool bActive = false;
	UPROPERTY() ERPGShieldStyle Style = ERPGShieldStyle::Arcane;
	UPROPERTY() float StartedAt = 0.f;
};
