#pragma once

#include "GameplayEffect.h"
#include "Combat/RPGSupportBuff.h"
#include "RPGSupportBuffEffect.generated.h"

/** GAS groups by definition on the recipient, including casts from different supporters. */
UCLASS(Abstract, NotBlueprintable)
class URPGSupportBuffEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	ERPGSupportBuff Kind = ERPGSupportBuff::Count;
protected:
	void Configure(ERPGSupportBuff InKind);
	void AddBonus(FGameplayAttribute Attribute, EGameplayModOp::Type Op, float Magnitude);
};

UCLASS()
class URPGSupportBuffHaste final : public URPGSupportBuffEffect
{
	GENERATED_BODY()
public:
	URPGSupportBuffHaste();
};

UCLASS()
class URPGSupportBuffProtection final : public URPGSupportBuffEffect
{
	GENERATED_BODY()
public:
	URPGSupportBuffProtection();
};

UCLASS()
class URPGSupportBuffValor final : public URPGSupportBuffEffect
{
	GENERATED_BODY()
public:
	URPGSupportBuffValor();
};
