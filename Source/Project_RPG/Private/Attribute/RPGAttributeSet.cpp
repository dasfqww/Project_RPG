// Fill out your copyright notice in the Description page of Project Settings.

#include "Attribute/RPGAttributeSet.h"
#include "Progression/RPGIntroOpportunity.h"
#include "Item/Loot/RPGLootSourceComponent.h"
#include "Component/Combat/RPGShieldComponent.h"
#include "Component/Combat/RPGCombatControlComponent.h"
#include "Riding/RPGRidingDamageScope.h"
#include "AI/RPGBossAIComponent.h"
#include "GameplayEffectExtension.h"
#include "GameplayEffectAggregator.h"
#include "GameplayEffectAggregatorLibrary.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "RPGGameplayTags.h"
#include "Interface/PawnUIInterface.h"
#include "Component/UI/PawnUIComponent.h"
#include "Component/UI/PlayerUIComponent.h"
#include "Character/RPGBaseCharacter.h"
#include "Character/RPGPlayer.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Net/UnrealNetwork.h"

#include "RPGDebugHelper.h"

URPGAttributeSet::URPGAttributeSet()
{
	InitCurrentHealth(1.f);
	InitMaxHealth(1.f);
	InitCurrentMana(1.f);
	InitMaxMana(1.f);
	InitCurrentStamina(100.f);
	InitMaxStamina(100.f);
	InitCurrentRage(1.f);
	InitMaxRage(1.f);
	InitCurrentIdentityGauge(0.f);
	InitMaxIdentityGauge(100.f);
	InitIdentityGainMultiplier(1.f);
	InitAttack(1.f);
	InitDefense(1.f);
	InitAttackSpeed(1.f);
	InitMoveSpeed(1.f);
	InitMoveSpeedPercent(0.f);
	InitAttackSpeedPercent(0.f);
	InitDrainLifePercent(0.f);
	InitDamageReductionPercent(0.f);
	InitCooldownReductionPercent(0.f);
	InitActiveEffectDuration(0.f);
	InitCriticalChance(0.3f);
	InitCriticalDamage(2.f);
	InitStaggerContributionBonusPercent(0.f);
}

void URPGAttributeSet::OnAttributeAggregatorCreated(const FGameplayAttribute& Attribute, FAggregator* Aggregator) const
{
	Super::OnAttributeAggregatorCreated(Attribute, Aggregator);
	if (Aggregator && Attribute == GetMoveSpeedAttribute())
		Aggregator->EvaluationMetaData = &FAggregatorEvaluateMetaDataLibrary::MostNegativeMod_AllPositiveMods;
}

void URPGAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, AttackSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MoveSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CurrentHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CurrentMana, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MaxMana, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CurrentStamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CurrentRage, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MaxRage, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CurrentIdentityGauge, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MaxIdentityGauge, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, IdentityGainMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, Attack, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, Defense, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, MoveSpeedPercent, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, AttackSpeedPercent, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, DrainLifePercent, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, DamageReductionPercent, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CooldownReductionPercent, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, TakeDamage, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CriticalChance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, CriticalDamage, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(URPGAttributeSet, StaggerContributionBonusPercent, COND_None, REPNOTIFY_Always);
}

void URPGAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	if (!CachedPawnUIInterface.IsValid())
	{
		CachedPawnUIInterface=TWeakInterfacePtr<IPawnUIInterface>(Data.Target.GetAvatarActor());
	}

	checkf(CachedPawnUIInterface.IsValid(), TEXT("%s didn't implement IPawnUIInterface"),
		*Data.Target.GetAvatarActor()->GetActorNameOrLabel());

	UPawnUIComponent* PawnUIComponent = CachedPawnUIInterface->GetPawnUIComponent();

	checkf(PawnUIComponent, TEXT("Couldn't extract a PawnUIComponent from %s"), 
		*Data.Target.GetAvatarActor()->GetActorNameOrLabel());

	if (Data.EvaluatedData.Attribute == GetCurrentHealthAttribute())
	{
		const float NewCurrentHealth = FMath::Clamp(GetCurrentHealth(), 0.f, GetMaxHealth());

		SetCurrentHealth(NewCurrentHealth);

		PawnUIComponent->OnCurrentHealthChanged.Broadcast(GetCurrentHealth()/GetMaxHealth());

		FString HealthText = FString::Printf(TEXT("%.0f/%.0f"), NewCurrentHealth, GetMaxHealth());

		PawnUIComponent->OnHealthTextChangedDelegate.Broadcast(HealthText);
	}

	if (Data.EvaluatedData.Attribute == GetCurrentManaAttribute())
	{
		const float NewCurrentMana = FMath::Clamp(GetCurrentMana(), 0.f, GetMaxMana());

		SetCurrentMana(NewCurrentMana);

		PawnUIComponent->OnCurrentManaChanged.Broadcast(GetCurrentMana() / GetMaxMana());

		FString ManaText = FString::Printf(TEXT("%.0f/%.0f"), NewCurrentMana, GetMaxMana());
		PawnUIComponent->OnManaTextChanged.Broadcast(ManaText);
	}

	if (Data.EvaluatedData.Attribute == GetCurrentStaminaAttribute())
	{
		SetCurrentStamina(FMath::Clamp(GetCurrentStamina(), 0.f, GetMaxStamina()));
	}

	if (Data.EvaluatedData.Attribute==GetCurrentRageAttribute())
	{
		const float NewCurrentRage = FMath::Clamp(GetCurrentRage(), 0.f, GetMaxRage());

		SetCurrentRage(NewCurrentRage);

		if (GetCurrentRage() == GetMaxRage())
		{
			URPGAbilityFunctionLibrary::AddGameplayTagToActorIfNone
				(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Rage_Full);
		}
		else if (GetCurrentRage() == 0.f)
		{
			URPGAbilityFunctionLibrary::AddGameplayTagToActorIfNone
				(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Rage_None);
		}
		else
		{
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound
				(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Rage_Full);
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound
				(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Rage_None);
		}

		if (UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(CachedPawnUIInterface->GetPawnUIComponent()))
		{
			PlayerUIComponent->OnCurrentRageChanged.Broadcast(GetCurrentRage()/GetMaxRage());
		}
	}

	if (Data.EvaluatedData.Attribute == GetCurrentIdentityGaugeAttribute())
	{
		const float NewCurrentIdentity = FMath::Clamp(GetCurrentIdentityGauge(), 0.f, GetMaxIdentityGauge());
		SetCurrentIdentityGauge(NewCurrentIdentity);

		// 게이지 상태에 따른 태그 관리
		if (GetCurrentIdentityGauge() == GetMaxIdentityGauge())
		{
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_None);
			URPGAbilityFunctionLibrary::AddGameplayTagToActorIfNone(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_Full);
		}
		else if (GetCurrentIdentityGauge() == 0.f)
		{
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_Full);
			URPGAbilityFunctionLibrary::AddGameplayTagToActorIfNone(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_None);
		}
		else
		{
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_Full);
			URPGAbilityFunctionLibrary::RemoveGameplayTagFromActorIfFound(Data.Target.GetAvatarActor(), RPGGameplayTags::Player_Status_Identity_None);
		}

		// UI 업데이트
		if (UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(CachedPawnUIInterface->GetPawnUIComponent()))
		{
			PlayerUIComponent->OnCurrentIdentityGaugeChanged.Broadcast(GetCurrentIdentityGauge() / GetMaxIdentityGauge());
		}
	}

	if (Data.EvaluatedData.Attribute==GetTakeDamageAttribute())
	{
		const float prevHealth = GetCurrentHealth();
		const int32 takeDamage = GetTakeDamage();

		//const float criticalChance = GetCriticalChance();
		////const float criticalDamageMultiplier = GetCriticalDamage();

		//bool IsCritical = false;

		//float RandomChance = FMath::RandRange(0.0f, 1.0f);
		//if (RandomChance <= criticalChance)
		//{
		//	IsCritical = true;
		//	// ġŸ ߻    
		//	//takeDamage *= criticalDamageMultiplier;
		//}
		//		
		////const int32 FinalTakeDamage = takeDamage;

		//ARPGBaseCharacter* TargetCharacter = Cast<ARPGBaseCharacter>(GetOwningActor());
		//if (TargetCharacter&&TargetCharacter->IsPlayerControlled())
		//{
		//	FVector Location;
		//	ARPGPlayer* Player = Cast<ARPGPlayer>(TargetCharacter);
		//	if (Player)
		//	{
		//		Location = Player->GetDamageFontComponent()->GetComponentLocation();
		//	}

		//	TargetCharacter->ShowDamageFont(takeDamage, Location, IsCritical, true);
		//	//Debug::Print("Player take damage..");
		//}

		//else
		//{
		//	TargetCharacter->ShowDamageFont(takeDamage, GetOwningActor()->GetActorLocation(), IsCritical, false);
		//	//Debug::Print("NPC take damage..");
		//}

		const auto* ShieldAvatar = Data.Target.GetAvatarActor();
		FRPGRidingDamageScope RidingDamage(Data.EffectSpec.GetContext().GetOriginalInstigatorAbilitySystemComponent(), &Data.Target);
		auto* Shield = ShieldAvatar ? ShieldAvatar->FindComponentByClass<URPGShieldComponent>() : nullptr;
		const FGameplayEffectContextHandle& DamageContext = Data.EffectSpec.GetContext();
		const float HealthDamage = Shield ? Shield->AbsorbDamage(takeDamage, DamageContext.GetHitResult(), DamageContext.GetEffectCauser()) : static_cast<float>(takeDamage);
		const float NewCurrentHealth = FMath::Clamp(prevHealth - HealthDamage, 0.f, GetMaxHealth());

		// Health and tag delegates can tear down the launch before the death ability runs.
		auto* DyingNPC = prevHealth > 0.f && NewCurrentHealth == 0.f
			? Cast<ARPGNonPlayerCharacter>(Data.Target.GetAvatarActor()) : nullptr;
		auto* DeathControl = IsValid(DyingNPC) && DyingNPC->HasAuthority() ? DyingNPC->GetCombatControlComponent() : nullptr;
		const FRPGAirborneDeath Flight = DeathControl ? DeathControl->CaptureAirborneDeath(DamageContext) : FRPGAirborneDeath{};
		SetCurrentHealth(NewCurrentHealth);
	
		if (auto* Opportunity = Cast<ARPGIntroOpportunityTarget>(Data.Target.GetAvatarActor()))
			Opportunity->ObserveDamage(Data, prevHealth, NewCurrentHealth);

		if (auto* Avatar = Data.Target.GetAvatarActor(); IsValid(Avatar) && Avatar->HasAuthority())
			if (auto* Loot = Avatar->FindComponentByClass<URPGLootSourceComponent>())
				Loot->NotifyDamage(Data, prevHealth, NewCurrentHealth);

		if (takeDamage > 0 && FMath::IsFinite(prevHealth) && prevHealth > 0.f)
			RidingDamage.Complete(FMath::Max(0.f, prevHealth - NewCurrentHealth),
				FMath::Max(0.f, static_cast<float>(takeDamage) - HealthDamage));

		/*const FString DebugString = FString::Printf(
			TEXT("prev Health: %f, TakeDamage: %d, NewCurrentHealth: %f"),
			prevHealth,
			FMath::RoundToInt32(FinalTakeDamage),
			NewCurrentHealth
		);

		Debug::Print(DebugString, FColor::Green);*/

		// ü UI Ʈ
		PawnUIComponent->OnCurrentHealthChanged.Broadcast(NewCurrentHealth / GetMaxHealth());

		//ݿø  Ȯغ.(ϴ ̴ )
		if (AActor* Owner = GetOwningActor())
		{
			if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(Owner))
			{
				if (UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent()))
				{				
					FString HealthText = FString::Printf(TEXT("%.0f/%.0f"), NewCurrentHealth, GetMaxHealth());
					PlayerUIComponent->OnHealthTextChangedDelegate.Broadcast(HealthText);
				}
			}
		}


		//TODO: notify the ui
		if (GetCurrentHealth() == 0.f)
		{
			// Boss death is terminal. Publish this loose tag through GAS/Iris as well as the local count.
			AActor* Avatar = Data.Target.GetAvatarActor();
			if (IsValid(Avatar) && Avatar->HasAuthority() && Avatar->FindComponentByClass<URPGBossAIComponent>())
			{
				if (!Data.Target.HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death))
				{
					Data.Target.AddLooseGameplayTag(RPGGameplayTags::Shared_Status_Death, 1, EGameplayTagReplicationState::TagOnly);
				}
			}
			else if (IsValid(Avatar) && Avatar->HasAuthority() && Avatar->IsA<ARPGNonPlayerCharacter>())
			{
				// Ordinary AI has no owning player connection. Publish server death
				// through GAS as well; clients never decide whether an NPC is dead.
				if (!Data.Target.HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death))
				{
					Data.Target.AddLooseGameplayTag(RPGGameplayTags::Shared_Status_Death, 1, EGameplayTagReplicationState::TagOnly);
				}
				if (Flight.ExecutionId && Avatar == DyingNPC && IsValid(DeathControl) && GetCurrentHealth() == 0.f
					&& Data.Target.GetAvatarActor() == Avatar && Data.Target.HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death))
				{
					DeathControl->PublishAirborneDeath(Flight);
				}
			}
			else
			{
				URPGAbilityFunctionLibrary::AddGameplayTagToActorIfNone(
					Data.Target.GetAvatarActor(),
					RPGGameplayTags::Shared_Status_Death
				);
			}
			
		}
	}
}

void URPGAttributeSet::OnRep_AttackSpeed(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, AttackSpeed, OldValue);
}

void URPGAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MoveSpeed, OldValue);
}

void URPGAttributeSet::OnRep_CurrentHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CurrentHealth, OldValue);
}

void URPGAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MaxHealth, OldValue);
}

void URPGAttributeSet::OnRep_CurrentMana(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CurrentMana, OldValue);
}

void URPGAttributeSet::OnRep_MaxMana(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MaxMana, OldValue);
}

void URPGAttributeSet::OnRep_CurrentStamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CurrentStamina, OldValue);
}

void URPGAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MaxStamina, OldValue);
}

void URPGAttributeSet::OnRep_CurrentRage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CurrentRage, OldValue);
}

void URPGAttributeSet::OnRep_MaxRage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MaxRage, OldValue);
}

void URPGAttributeSet::OnRep_CurrentIdentityGauge(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CurrentIdentityGauge, OldValue);
}

void URPGAttributeSet::OnRep_MaxIdentityGauge(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MaxIdentityGauge, OldValue);
}

void URPGAttributeSet::OnRep_IdentityGainMultiplier(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, IdentityGainMultiplier, OldValue);
}

void URPGAttributeSet::OnRep_Attack(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, Attack, OldValue);
}

void URPGAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, Defense, OldValue);
}

void URPGAttributeSet::OnRep_MoveSpeedPercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, MoveSpeedPercent, OldValue);
}

void URPGAttributeSet::OnRep_AttackSpeedPercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, AttackSpeedPercent, OldValue);
}

void URPGAttributeSet::OnRep_DrainLifePercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, DrainLifePercent, OldValue);
}

void URPGAttributeSet::OnRep_DamageReductionPercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, DamageReductionPercent, OldValue);
}

int32 URPGAttributeSet::MitigateIncomingDamage(const int32 Damage) const
{
	const float Percent = GetDamageReductionPercent();
	if (Damage <= 0 || !FMath::IsFinite(Percent) || Percent <= 0.f) return Damage;

	const double Scale = 1.0 - static_cast<double>(FMath::Min(Percent, 90.f)) / 100.0;
	return FMath::Max(1, FMath::RoundToInt32(static_cast<double>(Damage) * Scale));
}

void URPGAttributeSet::OnRep_CooldownReductionPercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CooldownReductionPercent, OldValue);
}

void URPGAttributeSet::OnRep_TakeDamage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, TakeDamage, OldValue);
}

void URPGAttributeSet::OnRep_CriticalChance(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CriticalChance, OldValue);
}

void URPGAttributeSet::OnRep_CriticalDamage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, CriticalDamage, OldValue);
}

void URPGAttributeSet::OnRep_StaggerContributionBonusPercent(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(URPGAttributeSet, StaggerContributionBonusPercent, OldValue);
}
