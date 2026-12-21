#include "GameplayEffect/RPGSupportBuffEffect.h"

#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGApprovedHitContext.h"
#include "Combat/RPGSupportBuffDetails.h"
#include "Component/RPGAbilitySystemComponent.h"

namespace
{
	const URPGSupportBuffEffect* Definition(ERPGSupportBuff Kind)
	{
		switch (Kind)
		{
		case ERPGSupportBuff::Haste: return GetDefault<URPGSupportBuffHaste>();
		case ERPGSupportBuff::Protection: return GetDefault<URPGSupportBuffProtection>();
		case ERPGSupportBuff::Valor: return GetDefault<URPGSupportBuffValor>();
		default: return nullptr;
		}
	}

	uint8 StackLimit(ERPGSupportBuff Kind)
	{
		return Kind == ERPGSupportBuff::Valor ? RPGSupportBuff::MaxValorStacks : 1;
	}
}

float RPGSupportBuff::Duration(ERPGSupportBuff Kind)
{
	switch (Kind)
	{
	case ERPGSupportBuff::Haste: return 5.f;
	case ERPGSupportBuff::Protection: return 8.f;
	case ERPGSupportBuff::Valor: return 6.f;
	default: return 0.f;
	}
}

bool FRPGSupportBuff::IsActive(double Now) const
{
	return Kind < ERPGSupportBuff::Count && Stacks > 0 && Stacks <= StackLimit(Kind)
		&& FMath::IsFinite(Now) && Now >= 0. && FMath::IsFinite(EndsAt) && EndsAt > Now;
}

void URPGSupportBuffEffect::Configure(ERPGSupportBuff InKind)
{
	Kind = InKind;
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(RPGSupportBuff::Duration(Kind)));
	// UE 5.9 exposes SetStackingType only to editor builds. Native defaults also run on servers.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = StackLimit(Kind);
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
	StackExpirationPolicy = EGameplayEffectStackingExpirationPolicy::ClearEntireStack;
	bFactorInStackCount = true;
}

void URPGSupportBuffEffect::AddBonus(FGameplayAttribute Attribute, EGameplayModOp::Type Op, float Magnitude)
{
	auto& Bonus = Modifiers.AddDefaulted_GetRef();
	Bonus.Attribute = Attribute;
	Bonus.ModifierOp = Op;
	Bonus.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Magnitude));
}

URPGSupportBuffHaste::URPGSupportBuffHaste()
{
	Configure(ERPGSupportBuff::Haste);
	AddBonus(URPGAttributeSet::GetAttackSpeedPercentAttribute(), EGameplayModOp::Additive, RPGSupportBuff::AttackSpeedPercent);
	AddBonus(URPGAttributeSet::GetMoveSpeedPercentAttribute(), EGameplayModOp::Additive, RPGSupportBuff::MoveSpeedPercent);
}

URPGSupportBuffProtection::URPGSupportBuffProtection()
{
	Configure(ERPGSupportBuff::Protection);
	AddBonus(URPGAttributeSet::GetDefenseAttribute(), EGameplayModOp::MultiplyCompound, 1.f + RPGSupportBuff::DefensePercent / 100.f);
}

URPGSupportBuffValor::URPGSupportBuffValor()
{
	Configure(ERPGSupportBuff::Valor);
	AddBonus(URPGAttributeSet::GetAttackAttribute(), EGameplayModOp::MultiplyAdditive, 1.f + RPGSupportBuff::AttackPercent / 100.f);
	AddBonus(URPGAttributeSet::GetCriticalChanceAttribute(), EGameplayModOp::Additive, RPGSupportBuff::CriticalPoints / 100.f);
}

bool RPGSupportBuff::Grant(ARPGPlayer& Source, ARPGPlayer& Target, ERPGSupportBuff Kind)
{
	const auto* Effect = Definition(Kind);
	const FRPGApprovedHitContext Lifetime(&Source, &Target);
	if (!Effect || !Lifetime.IsCurrent(&Source, &Target)) return false;
	auto* To = Target.GetRPGAbilitySystemComponent();
	auto Context = Source.GetRPGAbilitySystemComponent()->MakeEffectContext();
	Context.AddSourceObject(&Target);
	const auto Handle = To->ApplyGameplayEffectSpecToSelf(FGameplayEffectSpec(Effect, Context, 1.f));
	if (!Handle.IsValid() || !IsValid(To) || !To->GetActiveGameplayEffect(Handle)) return false;
	// Attribute listeners can reset the avatar while GAS is applying a modifier.
	if (!Lifetime.IsCurrent(&Source, &Target))
	{
		To->RemoveActiveGameplayEffect(Handle);
		return false;
	}
	return true;
}

void RPGSupportBuff::Remove(UAbilitySystemComponent* ASC, TOptional<ERPGSupportBuff> Kind)
{
	if (!IsValid(ASC) || !ASC->IsOwnerActorAuthoritative()) return;
	for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const auto* Active = ASC->GetActiveGameplayEffect(Handle);
		const auto* Effect = Active ? Cast<URPGSupportBuffEffect>(Active->Spec.Def) : nullptr;
		if (Effect && (!Kind || Effect->Kind == Kind.GetValue()) && Active->Spec.GetContext().GetSourceObject() == ASC->GetOwner())
			ASC->RemoveActiveGameplayEffect(Handle);
	}
}

TArray<FRPGSupportBuff> RPGSupportBuff::Read(const UAbilitySystemComponent* ASC, double Now)
{
	TArray<FRPGSupportBuff> Items;
	if (!IsValid(ASC) || !ASC->IsRegistered()) return Items;
	for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const auto* Active = ASC->GetActiveGameplayEffect(Handle);
		if (!Active || Active->bIsInhibited) continue;
		const auto* Effect = Cast<URPGSupportBuffEffect>(Active->Spec.Def);
		if (!Effect) continue;
		FRPGSupportBuff Item;
		Item.Kind = Effect->Kind;
		Item.Stacks = Active->Spec.GetStackCount();
		Item.EndsAt = Active->GetEndTime();
		if (Item.IsActive(Now)) Items.Add(Item);
	}
	Items.Sort([](const auto& A, const auto& B) { return A.Kind < B.Kind; });
	return Items;
}
