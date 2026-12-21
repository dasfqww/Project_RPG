#pragma once

#include "CoreMinimal.h"
#include "RPGSupportBuff.generated.h"

class ARPGPlayer;
class UAbilitySystemComponent;

UENUM()
enum class ERPGSupportBuff : uint8
{
	Haste,
	Protection,
	Valor,
	Count
};

/** Absolute expiry in the observer's clock. Party snapshots use GameState server time. */
USTRUCT()
struct PROJECT_RPG_API FRPGSupportBuff
{
	GENERATED_BODY()

	UPROPERTY() ERPGSupportBuff Kind = ERPGSupportBuff::Count;
	UPROPERTY() uint8 Stacks = 0;
	UPROPERTY() double EndsAt = 0.;

	bool operator==(const FRPGSupportBuff&) const = default;
	bool IsActive(double Now) const;
};

namespace RPGSupportBuff
{
	/** Native server callers must first approve the skill hit and select eligible allies. */
	PROJECT_RPG_API bool Grant(ARPGPlayer& Source, ARPGPlayer& Target, ERPGSupportBuff Kind);
	PROJECT_RPG_API void Remove(UAbilitySystemComponent* ASC, TOptional<ERPGSupportBuff> Kind = {});
	PROJECT_RPG_API TArray<FRPGSupportBuff> Read(const UAbilitySystemComponent* ASC, double Now);
	PROJECT_RPG_API float Duration(ERPGSupportBuff Kind);
}
