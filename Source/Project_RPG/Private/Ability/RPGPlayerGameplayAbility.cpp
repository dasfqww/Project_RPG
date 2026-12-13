// Fill out your copyright notice in the Description page of Project Settings.


#include "Ability/RPGPlayerGameplayAbility.h"
#include "Animation/RPGWeaponActionProfile.h"
#include "Animation/AnimMontage.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Skill/RPGClassSkillPolicy.h"
#include "Character/RPGPlayer.h"
#include "Controller/RPGPlayerController.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/RPGSecurityValidationComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Component/Combat/PlayerCombatComponent.h"
#include "Component/Combat/RPGCombatReactionComponent.h"
#include "Component/UI/PlayerUIComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Attribute/RPGPlayerSpeed.h"
#include "DataTable/SkillData.h"
#include "FunctionLibrary/RPGAbilityFunctionLibrary.h"
#include "FunctionLibrary/RPGCombatFunctionLibrary.h"
#include "Manager/SoundManager.h"
#include "Engine/World.h"
#include "Sound/SoundClass.h"
#include "GameInstance/RPGGameInstance.h"
#include "GameplayEffect/GE_CoolDown.h"
#include "NiagaraSystem.h"
#include "AI/RPGBossAIComponent.h"
#include "AI/RPGBossThreatComponent.h"
#include "EngineUtils.h"

#include "RPGGameplayTags.h"
#include "RPGDebugHelper.h"

namespace
{
FGameplayEffectQuery MakeRPGCooldownQuery(const UObject* CooldownSource)
{
	FGameplayEffectQuery Query;
	Query.EffectDefinition = UGE_CoolDown::StaticClass();
	Query.EffectSource = CooldownSource;
	return Query;
}
}

bool URPGPlayerGameplayAbility::CheckCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CheckCooldown(
		Handle,
		ActorInfo,
		OptionalRelevantTags))
	{
		return false;
	}

	const UAbilitySystemComponent* ASC =
		ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC || ASC->GetActiveEffects(
		MakeRPGCooldownQuery(GetRPGCooldownSourceObject())).IsEmpty())
	{
		return true;
	}

	if (OptionalRelevantTags)
	{
		const FGameplayTag& FailureTag =
			UAbilitySystemGlobals::Get().ActivateFailCooldownTag;
		if (FailureTag.IsValid())
		{
			OptionalRelevantTags->AddTag(FailureTag);
		}
	}
	return false;
}

void URPGPlayerGameplayAbility::ApplyCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC || !HasAuthorityOrPredictionKey(ActorInfo, &ActivationInfo))
	{
		return;
	}

	const URPGAttributeSet* Attributes = ASC->GetSet<URPGAttributeSet>();
	const float Percent = Attributes ? Attributes->GetCooldownReductionPercent() : 0.f;
	const float Scale = FMath::IsFinite(Percent) ? 1.f - FMath::Clamp(Percent, 0.f, 50.f) / 100.f : 1.f;

	const UGameplayEffect* LegacyCooldown = GetCooldownGameplayEffect();
	if (Scale < 1.f && LegacyCooldown && LegacyCooldown->DurationPolicy == EGameplayEffectDurationType::HasDuration)
	{
		FGameplayEffectSpecHandle LegacySpec = MakeOutgoingGameplayEffectSpec(
			Handle, ActorInfo, ActivationInfo, LegacyCooldown->GetClass(), GetAbilityLevel(Handle, ActorInfo));
		if (LegacySpec.IsValid())
		{
			const float Duration = LegacySpec.Data->GetDuration();
			if (FMath::IsFinite(Duration) && Duration > MinimumRepeatCooldown)
			{
				LegacySpec.Data->SetDuration(FMath::Max(MinimumRepeatCooldown, Duration * Scale), true);
			}
			ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, LegacySpec);
		}
	}
	else
	{
		Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
	}

	const float CooldownDuration =
		GetRPGCooldownDuration(Handle, ActorInfo);
	if (CooldownDuration <= 0.0f)
	{
		return;
	}

	FGameplayEffectSpecHandle CooldownSpec =
		MakeOutgoingGameplayEffectSpec(
			Handle,
			ActorInfo,
			ActivationInfo,
			UGE_CoolDown::StaticClass(),
			GetAbilityLevel(Handle, ActorInfo));
	if (!CooldownSpec.IsValid())
	{
		return;
	}

	CooldownSpec.Data->SetDuration(FMath::Max(MinimumRepeatCooldown, CooldownDuration * Scale), true);
	CooldownSpec.Data->GetContext().AddSourceObject(
		GetRPGCooldownSourceObject());
	ApplyGameplayEffectSpecToOwner(
		Handle,
		ActorInfo,
		ActivationInfo,
		CooldownSpec);
}

float URPGPlayerGameplayAbility::GetCooldownTimeRemaining(
	const FGameplayAbilityActorInfo* ActorInfo) const
{
	float TimeRemaining =
		Super::GetCooldownTimeRemaining(ActorInfo);
	const UAbilitySystemComponent* ASC =
		ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC)
	{
		return TimeRemaining;
	}

	for (const float GuardTime :
		ASC->GetActiveEffectsTimeRemaining(
			MakeRPGCooldownQuery(GetRPGCooldownSourceObject())))
	{
		TimeRemaining = FMath::Max(TimeRemaining, GuardTime);
	}
	return TimeRemaining;
}

void URPGPlayerGameplayAbility::GetCooldownTimeRemainingAndDuration(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	float& TimeRemaining,
	float& CooldownDuration) const
{
	Super::GetCooldownTimeRemainingAndDuration(
		Handle,
		ActorInfo,
		TimeRemaining,
		CooldownDuration);

	const UAbilitySystemComponent* ASC =
		ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC)
	{
		return;
	}

	for (const TPair<float, float>& GuardCooldown :
		ASC->GetActiveEffectsTimeRemainingAndDuration(
			MakeRPGCooldownQuery(GetRPGCooldownSourceObject())))
	{
		if (GuardCooldown.Key > TimeRemaining)
		{
			TimeRemaining = GuardCooldown.Key;
			CooldownDuration = GuardCooldown.Value;
		}
	}
}

float URPGPlayerGameplayAbility::GetRPGCooldownDuration(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo) const
{
	return FMath::IsFinite(MinimumRepeatCooldown)
		? FMath::Max(MinimumRepeatCooldown, 1.0f)
		: 1.0f;
}

const UObject* URPGPlayerGameplayAbility::GetRPGCooldownSourceObject() const
{
	return GetClass();
}

bool URPGPlayerGameplayAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, 
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, 
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	// �θ� Ŭ������ �⺻ ���� �˻�
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;  // �θ� Ŭ�������� ������ �������� ������ �ٷ� false ��ȯ
	}

	if (ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
	{
		
		UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

		if (ASC)
		{
			// AbilitySystemComponent�� ����� ��� �±׸� ��������
			const FGameplayTagContainer& AppliedTags = ASC->GetOwnedGameplayTags();

			// �±׸� ���������� ���
			for (const FGameplayTag& Tag : AppliedTags)
			{
				UE_LOG(LogTemp, Warning, TEXT("Applied Tag: %s"), *Tag.ToString());
			}
		}
		
		// ���� ���� üũ: Player.Status.Rage.Activating �±װ� �ִ��� Ȯ��
		if (GetAssetTags().HasTag(FGameplayTag::RequestGameplayTag(FName("Player.Ability.IdentitySkill"))))
		{
			// IdentitySkill �±װ� �̹� ���� ���� ���� �Ұ�
			if (ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(FName("Player.Status.Rage.Active"))))
			{
				return true;  // �̹� IdentitySkill �±װ� ������ ��� �Ұ�
			}

			else
			{
				return false;
			}
		}		
	}

	const UAbilitySystemComponent* AbilitySystemComponent =
		ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const URPGAttributeSet* AttributeSet =
		AbilitySystemComponent
			? AbilitySystemComponent->GetSet<URPGAttributeSet>()
			: nullptr;

	if (bUseLegacyManualManaCost && AttributeSet)
	{
		float CurrentMana = AttributeSet->GetCurrentMana();       // ���� ���� ��������
		float ManaCost = RequireManaCost;                    // ���� �Ҹ� �������� (�Լ��� ���� ����)

		if (ManaCost > 0.0f && CurrentMana < ManaCost)
		{
			UE_LOG(LogTemp, Warning, TEXT("Not enough mana!"));  // ���� ���� �޽��� ���
			return false;  // ������ �����ϸ� Ȱ��ȭ �Ұ�
		}
	}

	return true;  // ��� ������ �����Ǹ� Ȱ��ȭ
}

void URPGPlayerGameplayAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, 
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// A per-execution instance does not receive the grant-time OnAvatarSet callback.
	const URPGAttributeSet* Attributes = RefreshAttributeSetFromActorInfo(ActorInfo);
	if (!Attributes)
	{
		UE_LOG(LogTemp, Error, TEXT("RPG_ABILITY_ATTRIBUTES_UNAVAILABLE Ability=%s"), *GetName());
	}
	// Capture before Super/Blueprint callbacks; never acquire a new encounter at impact.
	CaptureLegacyBossEncounters(ActorInfo ? Cast<APawn>(ActorInfo->AvatarActor.Get()) : nullptr);
	if (!ApplyManaCost(ActorInfo)) // ���� �Ҹ� ���� ��
	{
		UE_LOG(LogTemp, Warning, TEXT("Not enough mana to activate ability."));

		EndAbility(Handle, ActorInfo, ActivationInfo, true, true); // �����Ƽ ����
		return;
	}

	AttackSpeed = Attributes ? RPGPlayerSpeed::AttackScale(*Attributes) : 1.0f;

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void URPGPlayerGameplayAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo)) return;
	LegacyBossEncounters.Reset();
	LegacyBossSource.Reset();
	LegacyBossController.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);


}

void URPGPlayerGameplayAbility::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	CachedPlayer.Reset();
	CachedPlayerController.Reset();
	Super::OnAvatarSet(ActorInfo, Spec);

	// Only abilities with an authored legacy skill row read the shared table.
	if (!SkillName.IsNone()) LoadSkillData(SkillName);
}

ARPGPlayer* URPGPlayerGameplayAbility::GetPlayerCharacterFromActorInfo()
{
	CachedPlayer = CurrentActorInfo ? Cast<ARPGPlayer>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
	return CachedPlayer.Get();
}

ARPGPlayerController* URPGPlayerGameplayAbility::GetPlayerControllerFromActorInfo()
{
	CachedPlayerController = CurrentActorInfo ? Cast<ARPGPlayerController>(CurrentActorInfo->PlayerController.Get()) : nullptr;
	return CachedPlayerController.Get();
}

UPlayerCombatComponent* URPGPlayerGameplayAbility::GetPlayerCombatComponentFromActorInfo()
{
	const ARPGPlayer* Player = GetPlayerCharacterFromActorInfo();
	return Player ? Player->GetPlayerCombatComponent() : nullptr;
}

FGameplayEffectSpecHandle URPGPlayerGameplayAbility::MakePlayerDamageEffectSpecHandle
	(TSubclassOf<UGameplayEffect> EffectClass, float InDamage)
{
	AActor* SourceActor = GetAvatarActorFromActorInfo();
	if (!SourceActor || !SourceActor->HasAuthority() || !EffectClass ||
		!FMath::IsFinite(InDamage) || InDamage <= 0.0f)
	{
		return FGameplayEffectSpecHandle();
	}
	if (URPGSecurityValidationComponent* Security =
		SourceActor->FindComponentByClass<URPGSecurityValidationComponent>())
	{
		FString RejectionReason;
		if (!Security->ValidateDamage(InDamage, RejectionReason))
		{
			return FGameplayEffectSpecHandle();
		}
	}

	FGameplayEffectContextHandle ContextHandle = GetRPGAbilitySystemComponentFromActorInfo()->MakeEffectContext();
	ContextHandle.SetAbility(this);
	ContextHandle.AddSourceObject(GetAvatarActorFromActorInfo());
	ContextHandle.AddInstigator(GetAvatarActorFromActorInfo(), GetAvatarActorFromActorInfo());

	FGameplayEffectSpecHandle EffectSpecHandle = GetRPGAbilitySystemComponentFromActorInfo()->MakeOutgoingSpec(
		EffectClass,
		GetAbilityLevel(),
		ContextHandle
	);
	if (!EffectSpecHandle.IsValid())
	{
		return FGameplayEffectSpecHandle();
	}

	EffectSpecHandle.Data->SetSetByCallerMagnitude(
		RPGGameplayTags::Shared_SetByCaller_BaseDamage,
		InDamage
	);

	return EffectSpecHandle;
}

void URPGPlayerGameplayAbility::OnCompleteCallBack()
{
	bool bReplicatedEndAbility = true;
	bool bWasCancelled = false;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, bReplicatedEndAbility, bWasCancelled);
}

void URPGPlayerGameplayAbility::OnInterruptedCallback()
{
	bool bReplicatedEndAbility = true;
	bool bWasCancelled = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, bReplicatedEndAbility, bWasCancelled);
}

void URPGPlayerGameplayAbility::PlaySkillMontage()
{
	
}

//float URPGPlayerGameplayAbility::CalculateCriticalDamage(AActor* InCachedTargetActor, float InDamage)
//{
//	//CachedAttributeSet = GetAbilitySystemComponent()->GetSet<URPGAttributeSet>();
//
//	float CriticalChance = CachedAttributeSet->GetCriticalChance();
//	float CriticalDamageMultiplier = CachedAttributeSet->GetCriticalDamage();
//
//	// ���� Ȯ���� ġ��Ÿ ���� �Ǵ�
//	float RandomChance = FMath::RandRange(0.0f, 1.0f);
//	if (RandomChance <= CriticalChance)
//	{
//		// ġ��Ÿ �߻� �� ������ ���� ����
//		InDamage *= CriticalDamageMultiplier;
//
//		Debug::Print("Calc Damage: ", InDamage);
//
//		//DisplayDamageEffect(InCachedTargetActor, InDamage, true);
//	}
//	else
//	{
//		//DisplayDamageEffect(InCachedTargetActor, InDamage, false);
//	}
//
//	return InDamage;
//}

void URPGPlayerGameplayAbility::ExecWaitGameplayEvent()
{
	/*if (IsPendingKillEnabled())
	{
		UE_LOG(LogTemp, Error, TEXT("URPGPlayerGameplayAbility is not valid or is pending kill!"));
		return;
	}*/

	// ���� �½�ũ ���� (�ߺ� ��� ����)
	if (WaitGameplayEventTask)
	{
		WaitGameplayEventTask->EndTask();
		WaitGameplayEventTask = nullptr;
	}


	WaitGameplayEventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this,
		EventTag,
		nullptr,
		false,  // bOnlyTriggerOnce: �̺�Ʈ�� �� ���� Ʈ���ŵ��� ����
		true   // bMatchExact: �±װ� ��Ȯ�� ��ġ�ؾ� �ϴ��� ����
	);


	if (WaitGameplayEventTask)
	{
		WaitGameplayEventTask->EventReceived.AddDynamic(this, &URPGPlayerGameplayAbility::OnGameplayEventReceived);

		WaitGameplayEventTask->ReadyForActivation();
	}
}

void URPGPlayerGameplayAbility::OnGameplayEventReceived(FGameplayEventData Payload)
{
	/*UE_LOG(LogTemp, Log, TEXT("GameplayEvent Received!"));
	UE_LOG(LogTemp, Log, TEXT("EventTag: %s"), *Payload.EventTag.ToString());
	UE_LOG(LogTemp, Log, TEXT("Instigator: %s"), *GetNameSafe(Payload.Instigator));
	UE_LOG(LogTemp, Log, TEXT("Target: %s"), *GetNameSafe(Payload.Target));
	UE_LOG(LogTemp, Log, TEXT("OptionalObject: %s"), *GetNameSafe(Payload.OptionalObject));
	UE_LOG(LogTemp, Log, TEXT("ContextHandle: %s"), *Payload.ContextHandle.ToString());
	UE_LOG(LogTemp, Log, TEXT("InstigatorTags: %s"), *Payload.InstigatorTags.ToStringSimple());
	UE_LOG(LogTemp, Log, TEXT("TargetTags: %s"), *Payload.TargetTags.ToStringSimple());
	UE_LOG(LogTemp, Log, TEXT("EventMagnitude: %f"), Payload.EventMagnitude);*/

	if (Payload.EventTag==RPGGameplayTags::Shared_Event_Hit)
	{
		HandleApplyDamage(Payload);
	}

	else if (Payload.EventTag==RPGGameplayTags::Player_Event_AOE)
	{
		HandleApplyAOEDamage(Payload);
	}
}

void URPGPlayerGameplayAbility::LoadSkillData(const FName& SkillRowName)
{
	if (UWorld* World = GetWorld())
	{
		if (URPGGameInstance* GameInstance = Cast<URPGGameInstance>(World->GetGameInstance()))
		{
			const FRPGSkillDataTable* SkillRow = GameInstance->GetSkillData(SkillRowName);
			if (SkillRow)
			{
				RequireManaCost = SkillRow->ManaCost;
				SkillDamage = SkillRow->AttackPower;
				GainIdentityAmount = SkillRow->IdentityGainAmount;
			}
		}
	}	
}

void URPGPlayerGameplayAbility::HandleApplyDamage(const FGameplayEventData& InGameplayEventData)
{
	//Super::HandleApplyDamage(InGameplayEventData);

	AActor* CachedTargetActor = const_cast<AActor*>(InGameplayEventData.Target.Get());
	AActor* SourceActor = GetAvatarActorFromActorInfo();
	const APawn* SourcePawn = Cast<APawn>(SourceActor);
	const APawn* TargetPawn = Cast<APawn>(CachedTargetActor);
	if (!SourceActor || !SourceActor->HasAuthority() ||
		!SourcePawn || !TargetPawn ||
		!URPGCombatFunctionLibrary::IsTargetPawnHostile(
			const_cast<APawn*>(SourcePawn),
			const_cast<APawn*>(TargetPawn)))
	{
		return;
	}

	const FVector ImpactPoint = CachedTargetActor->GetActorLocation();
	const FHitResult ServerHit(
		CachedTargetActor,
		nullptr,
		ImpactPoint,
		(ImpactPoint - SourceActor->GetActorLocation()).GetSafeNormal());

	if (URPGAbilityFunctionLibrary::NativeDoesActorHaveTag(CachedTargetActor, RPGGameplayTags::Shared_Status_Invincible))
	{
		DisplayInvincibleEffect(CachedTargetActor);

		return;
	}

	float Damage = SkillDamage;
	const ERPGAttackHitReactionPolicy ReactionPolicy = GetGrantedHitReactionPolicy();
	const float StunDuration = GetGrantedStunDuration();
	const FRPGKnockbackSettings Knockback = GetGrantedKnockback();
	const FRPGSlowSettings Slow = GetGrantedSlow();
	const FRPGBurnSettings Burn = GetGrantedBurn();
	const FRPGDefenseReductionSettings DefenseReduction = GetGrantedDefenseReduction();
	const FRPGDamageTakenIncreaseSettings DamageTakenIncrease = GetGrantedDamageTakenIncrease();
	const FRPGAdditionalDebuffSettings AdditionalDebuffs = GetGrantedAdditionalDebuffs();
	const FRPGStaggerSettings Stagger = GetGrantedStagger();
	const FRPGApprovedHitContext HitContext(SourceActor, CachedTargetActor);

	//float CalcDamage = CalculateCriticalDamage(CachedTargetActor, Damage);

	FGameplayEffectSpecHandle GameplayEffectSpecHandle;
	GameplayEffectSpecHandle =
		MakePlayerDamageEffectSpecHandle(DamageEffectClass, Damage);

	//ERPGSuccessType SuccessType;

	FHitResult VisualHit = ServerHit;
	if (const auto* Combat = SourceActor->FindComponentByClass<UPlayerCombatComponent>())
	{
		Combat->TryGetCurrentServerWeaponHit(CachedTargetActor, VisualHit);
	}
	if (!ApplyLegacyDamageToServerHit(ServerHit, GameplayEffectSpecHandle))
	{
		return;
	}
	URPGCombatReactionComponent::PresentApprovedImpact(SourceActor, VisualHit, HitEffect);

	FGameplayEffectContextHandle EmptyContext;
	K2_ExecuteGameplayCue(WeaponHitSoundCueTag, EmptyContext);

	FGameplayEventData EventData;

	// Instigator�� �����Ƽ �����ڷ� ����
	if (CurrentActorInfo)
	{
		EventData.Instigator = CurrentActorInfo->OwnerActor.Get();
	}

	EventData.Target = CachedTargetActor;

	// �̺�Ʈ ����(��Ʈ ���׼� �±� ����)
	if (!TryRouteApprovedHitReaction(ServerHit, ReactionPolicy, StunDuration, Knockback, Slow, HitContext, Burn, Stagger, DefenseReduction, DamageTakenIncrease, AdditionalDebuffs))
	{
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(CachedTargetActor, HitReactTag, EventData);
	}

	GainIdentity();
}

bool URPGPlayerGameplayAbility::ApplyLegacyDamageToServerHit(const FHitResult& ServerHit,
	const FGameplayEffectSpecHandle& DamageSpec)
{
	AActor* Target = ServerHit.GetActor();
	auto* Threat = IsValid(Target) ? Target->FindComponentByClass<URPGBossThreatComponent>() : nullptr;
	const auto* Boss = IsValid(Target) ? Target->FindComponentByClass<URPGBossAIComponent>() : nullptr;
	if (Threat || Boss)
	{
		APawn* Source = Cast<APawn>(GetAvatarActorFromActorInfo());
		const int32* Encounter = Threat ? LegacyBossEncounters.Find(Threat) : nullptr;
		if (!IsActive() || !Threat || !IsValid(Source) || !Source->HasAuthority() ||
			Source != LegacyBossSource.Get() || !LegacyBossController.IsValid() ||
			Source->GetController() != LegacyBossController.Get() || !Encounter || *Encounter <= 0 ||
			!DamageSpec.IsValid()) return false; // A boss must never fall through to generic NPC damage.
		// AOE shares one spec across targets: keep each actual server hit in its own context.
		FGameplayEffectSpecHandle HitSpec(new FGameplayEffectSpec(*DamageSpec.Data));
		FGameplayEffectContextHandle Context = DamageSpec.Data->GetContext().Duplicate();
		Context.AddHitResult(ServerHit, true);
		HitSpec.Data->SetContext(Context);
		float HealthDamage = 0.f;
		bool bThreatAdded = false;
		return Threat->ApplyDamageFromServerHit(Source, ServerHit, HitSpec, *Encounter,
			BuildLegacyDamageSecurityProfile(), HealthDamage, bThreatAdded);
	}
	return URPGAbilityFunctionLibrary::ApplyGameplayEffectSpecHandleToServerHit(
		GetAvatarActorFromActorInfo(), ServerHit, DamageSpec, BuildLegacyDamageSecurityProfile());
}

void URPGPlayerGameplayAbility::CaptureLegacyBossEncounters(APawn* Source)
{
	++LegacyDamageActivationSerial;
	LegacyBossEncounters.Reset();
	LegacyBossSource.Reset();
	LegacyBossController.Reset();
	if ((EventTag != RPGGameplayTags::Player_Event_AOE && EventTag != RPGGameplayTags::Shared_Event_Hit) ||
		!IsValid(Source) || !Source->HasAuthority() || !IsValid(Source->GetController()) || !Source->GetWorld()) return;
	LegacyBossSource = Source;
	LegacyBossController = Source->GetController();
	for (TActorIterator<APawn> It(Source->GetWorld()); It; ++It)
	{
		const auto* Boss = It->FindComponentByClass<URPGBossAIComponent>();
		auto* Threat = It->FindComponentByClass<URPGBossThreatComponent>();
		if (Boss && Threat && Boss->GetBossState().EncounterState == ERPGBossEncounterState::InCombat)
			LegacyBossEncounters.Add(Threat, Boss->GetBossState().EncounterId);
	}
}

void URPGPlayerGameplayAbility::HandleApplyAOEDamage(const FGameplayEventData& InGameplayEventData)
{
	AActor* SourceActor = GetAvatarActorFromActorInfo();
	if (!IsActive() || !SourceActor || !SourceActor->HasAuthority())
	{
		return;
	}
	TArray<FHitResult> HitResults;

	FVector Origin = GetAvatarActorFromActorInfo()->GetActorLocation();
	float Radius = 200.f;  // ���� �ݰ�
	FVector HalfSize = FVector(200.f, 200.f, 100.f);
	FRotator Rotation = FRotator::ZeroRotator;

	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_Pawn));  // Pawn Ÿ�Ը� üũ

	switch (AOETraceType)
	{
	case EAOETraceType::Box:
		HitResults = URPGCombatFunctionLibrary::DoBoxTrace(GetWorld(), Origin, HalfSize, Rotation
			,50.f, ObjectTypes);
		break;
	case EAOETraceType::Sphere:
		HitResults = URPGCombatFunctionLibrary::DoSphereTrace(GetWorld(),
			Origin, Radius, 50.f, ObjectTypes, GetAvatarActorFromActorInfo());
		break;
	case EAOETraceType::Cone:
		break;
	case EAOETraceType::Capsule:
		break;
	default:
		break;
	}

	float Damage =SkillDamage;

	//Debug::Print("AOE Damage: ", WeaponBaseDamage);

	const FGameplayEffectSpecHandle GameplayEffectSpecHandle =
		MakePlayerDamageEffectSpecHandle(DamageEffectClass, Damage);
	if (!GameplayEffectSpecHandle.IsValid())
	{
		return;
	}

	const FRPGSkillSecurityProfile SecurityProfile =
		BuildLegacyDamageSecurityProfile();
	TSet<TWeakObjectPtr<AActor>> AppliedActors;
	int32 AppliedTargetCount = 0;
	const uint32 ActivationSerial = LegacyDamageActivationSerial;
	for (const FHitResult& Hit : HitResults)
	{
		// Instant GE callbacks may end and restart this same per-actor instance.
		if (!IsActive() || ActivationSerial != LegacyDamageActivationSerial ||
			GetAvatarActorFromActorInfo() != SourceActor) break;
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || AppliedActors.Contains(HitActor) ||
			AppliedTargetCount >= SecurityProfile.MaximumTargetsPerQuery)
		{
			continue;
		}
		if (!ApplyLegacyDamageToServerHit(Hit, GameplayEffectSpecHandle))
		{
			continue;
		}

		AppliedActors.Add(HitActor);
		++AppliedTargetCount;
		FGameplayEffectContextHandle EmptyContext;
		K2_ExecuteGameplayCue(WeaponHitSoundCueTag, EmptyContext);
		URPGCombatReactionComponent::PresentApprovedImpact(SourceActor, Hit, HitEffect);
	}

	if (AppliedTargetCount > 0 && IsActive() && ActivationSerial == LegacyDamageActivationSerial)
	{
		GainIdentity();
	}
}

FRPGSkillSecurityProfile
URPGPlayerGameplayAbility::BuildLegacyDamageSecurityProfile() const
{
	FRPGSkillSecurityProfile Profile;
	Profile.MaximumServerHitDistance = LegacyServerDirectHitDistance;
	Profile.HitLocationTolerance = LegacyServerHitLocationTolerance;
	Profile.MaximumTargetsPerQuery = FMath::Max(
		1,
		LegacyMaximumTargetsPerDamageEvent);
	Profile.MaximumHitsPerActivation = Profile.MaximumTargetsPerQuery;
	Profile.MaximumDamagePerHit = LegacyMaximumDamagePerHit;
	return Profile;
}

void URPGPlayerGameplayAbility::GainIdentity()
{
	AActor* SourceActor = GetAvatarActorFromActorInfo();
	if (!SourceActor || !SourceActor->HasAuthority())
	{
		return;
	}
	const auto* Policy = IRPGClassSkillPolicy::FindFor(SourceActor);
	if (Policy && Policy->UsesConfirmedIdentityGain(SourceActor)) return;

	UAbilitySystemComponent* ASC = CurrentActorInfo->AbilitySystemComponent.Get();

	// IdentitySkill �±װ� �̹� ���� ���� ���� �Ұ�
	if (ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(FName("Player.Status.Rage.Active"))))
	{
		return;  // �̹� IdentitySkill �±װ� ������ ��� �Ұ�
	}
		
	float IdentityGainAmount = GainIdentityAmount;

	// �����÷��� ����Ʈ�� ���޷� ����
	FGameplayEffectSpecHandle EffectSpecHandle = MakeOutgoingGameplayEffectSpec(GainIdentityEffectClass, 1.0f);

	if (EffectSpecHandle.IsValid())
	{
		FGameplayEffectSpec* EffectSpec = EffectSpecHandle.Data.Get();
		if (EffectSpec)
		{
			// SetByCaller�� ���޷� ����
			FGameplayTag IdentityGainTag = 
				FGameplayTag::RequestGameplayTag(FName("Player.Ability.Skill.GainIdentity"));
			EffectSpec->SetSetByCallerMagnitude(IdentityGainTag, IdentityGainAmount);
		}

		// Effect�� ����
		ApplyGameplayEffectSpecToOwner(CurrentSpecHandle, 
			CurrentActorInfo, CurrentActivationInfo, EffectSpecHandle);

	}
}

//FGameplayEffectSpecHandle URPGPlayerGameplayAbility::MakeCoolDownGameplayEffect()
//{
//	//float CooldownTime = CoolTime;
//
//	if (!CooldownGameplayEffectClass)  // UPROPERTY�� ����ص� ��ٿ� GE Ŭ����
//	{
//		UE_LOG(LogTemp, Warning, TEXT("CooldownGameplayEffectClass is null!"));
//		return nullptr;
//	}
//
//	// ���� ����
//	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingGameplayEffectSpec(CooldownGameplayEffectClass, GetAbilityLevel());
//
//	if (SpecHandle.IsValid())
//	{
//		// SetByCaller �� ���� (CoolTime�� �� Ability�� �ִ� float ����)
//		SpecHandle.Data->SetSetByCallerMagnitude(
//			FGameplayTag::RequestGameplayTag(FName("Player.Ability.Skill.CoolDown")),
//			CoolTime
//		);
//	}
//
//	return SpecHandle;
//}

void URPGPlayerGameplayAbility::CoolDown()
{
	CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);

	GetPlayerCharacterFromActorInfo()->
		GetPlayerUIComponent()->
		OnAbilityCooldownBegin.Broadcast(
			InputTag, 
			GetCooldownTimeRemaining(CurrentActorInfo),
			GetCooldownTimeRemaining(CurrentActorInfo));
}

bool URPGPlayerGameplayAbility::ApplyManaCost(const FGameplayAbilityActorInfo* ActorInfo)
{
	if (!bUseLegacyManualManaCost)
	{
		return true;
	}
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (!AvatarActor || !AvatarActor->HasAuthority())
	{
		// Predicted clients wait for the authoritative replicated attribute.
		return AvatarActor != nullptr;
	}

	UAbilitySystemComponent* AbilitySystemComponent = ActorInfo->AbilitySystemComponent.Get();
	if (!IsValid(AbilitySystemComponent)) return false;
	const URPGAttributeSet* AttributeSet = AbilitySystemComponent->GetSet<URPGAttributeSet>();

	if (AttributeSet)
	{
		float CurrentMana = AttributeSet->GetCurrentMana();
		float ManaCost = RequireManaCost;  // �����Ƽ���� �ٸ� ���� �Ҹ��� ������ �� �ִٰ� ����

		if (ManaCost <= 0.0f)  // ���� �Ҹ� 0�̰ų� ������� �׳� ���
		{
			return true;
		}

		if (CurrentMana >= ManaCost)
		{
			AbilitySystemComponent->ApplyModToAttribute(AttributeSet->GetCurrentManaAttribute(),
				EGameplayModOp::Additive, -ManaCost);

			// ActorInfo�κ��� PawnUIComponent�� �����ɴϴ�.
			if (ActorInfo)
			{
				// Pawn UI �������̽��� ĳ�����Ͽ� ���
				if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(ActorInfo->OwnerActor))
				{
					// UI ������Ʈ�� ����
					if (UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent()))
					{
						// ���α׷��� �� UI�� ���̵��� ��������Ʈ ȣ��
						PlayerUIComponent->OnCurrentManaChanged.Broadcast
							(AttributeSet->GetCurrentMana()/AttributeSet->GetMaxMana());  // ���α׷��� �� ǥ��
						
						FString ManaText = FString::Printf(TEXT("%.0f/%.0f"),
							AttributeSet->GetCurrentMana(), AttributeSet->GetMaxMana());
						PlayerUIComponent->OnManaTextChanged.Broadcast(ManaText);
					}
				}
			}

			UE_LOG(LogTemp, Log, TEXT("Mana reduced by %f. Current Mana: %f"), ManaCost, CurrentMana - ManaCost);
			return true;  // ���� �Ҹ� ����
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Not enough mana! Current Mana: %f, Required Mana: %f"), CurrentMana, ManaCost);
		}
	}

	return false;  // ���� �Ҹ� ����
}

void URPGPlayerGameplayAbility::ShowProgressBar(const FGameplayAbilityActorInfo* ActorInfo)
{
	if (ActorInfo)
	{
		// Pawn UI �������̽��� ĳ�����Ͽ� ���
		if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(ActorInfo->OwnerActor))
		{
			// UI ������Ʈ�� ����
			if (UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent()))
			{
				// ���α׷��� �� UI�� ���̵��� ��������Ʈ ȣ��
				PlayerUIComponent->OnProgressBarShow.Broadcast();  // ���α׷��� �� ǥ��
				PlayerUIComponent->OnProgressBarTextChanged.Broadcast(SkillName);
			}
		}
	}
}

void URPGPlayerGameplayAbility::HiddenProgressBar(const FGameplayAbilityActorInfo* ActorInfo)
{
	// ActorInfo�κ��� PawnUIComponent�� �����ɴϴ�.
	if (ActorInfo)
	{
		// Pawn UI �������̽��� ĳ�����Ͽ� ���
		if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(ActorInfo->OwnerActor))
		{
			// UI ������Ʈ�� ����
			if (UPlayerUIComponent* PawnUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent()))
			{
				// ���α׷��� �� UI�� ���̵��� ��������Ʈ ȣ��
				PawnUIComponent->OnProgressBarHidden.Broadcast();  // ���α׷��� �� ǥ��
			}
		}
	}
}

void URPGPlayerGameplayAbility::ShowProcessBarFilling(FString& TimeText, float CurremtTime, float RequireTime)
{
	// AbilityActorInfo�� ����Ͽ� ActorInfo ��������
	if (CurrentActorInfo)
	{
		if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(CurrentActorInfo->OwnerActor))
		{
			UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent());
			if (PlayerUIComponent)
			{
				PlayerUIComponent->OnCurrentProgressChanged.Broadcast(CurremtTime / RequireTime);
				PlayerUIComponent->OnProgressTimeChanged.Broadcast(TimeText);
			}
		}
	}
}

void URPGPlayerGameplayAbility::ProgessCompleted()
{
	if (CurrentActorInfo)
	{
		if (IPawnUIInterface* PawnUIInterface = Cast<IPawnUIInterface>(CurrentActorInfo->OwnerActor))
		{
			UPlayerUIComponent* PlayerUIComponent = Cast<UPlayerUIComponent>(PawnUIInterface->GetPawnUIComponent());
			if (PlayerUIComponent)
			{
				PlayerUIComponent->OnChargeCompleted.Broadcast();
			}
		}
	}
}

UAnimMontage* URPGPlayerGameplayAbility::ResolveWeaponRollMontage(UAnimMontage* Fallback) const
{
	const auto* Actor = GetAvatarActorFromActorInfo();
	const auto* Loadout = Actor ? Actor->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>() : nullptr;
	auto* Weapon = Loadout && Loadout->GetCarryState() == ERPGWeaponCarryState::Drawn ? Loadout->GetPresentationWeapon() : nullptr;
	const auto* Profile = Weapon ? Weapon->GetActionProfile() : nullptr;
	auto* Roll = Profile ? Profile->Roll.Get() : nullptr;
	return Fallback && Roll && Roll->GetSkeleton() == Fallback->GetSkeleton() && Roll->HasRootMotion()
		&& Roll->IsValidSlot(TEXT("FullBodySlot")) && FMath::IsNearlyEqual(Roll->GetPlayLength(), Fallback->GetPlayLength())
		? Roll : Fallback;
}
