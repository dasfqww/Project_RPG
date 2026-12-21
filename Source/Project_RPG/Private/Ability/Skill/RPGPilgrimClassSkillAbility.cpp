#include "Ability/Skill/RPGPilgrimClassSkillAbility.h"

#include "Animation/AnimMontage.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "Attribute/RPGAttributeSet.h"
#include "Character/RPGPlayer.h"
#include "Combat/RPGApprovedHitContext.h"
#include "Combat/RPGSupportBuff.h"
#include "Combat/RPGSupportBuffDetails.h"
#include "Combat/HitQuery/RPGHitQuerySubsystem.h"
#include "Component/Combat/RPGCombatReactionComponent.h"
#include "Component/Combat/RPGShieldComponent.h"
#include "Component/RPGAbilitySystemComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Engine/World.h"
#include "GameMode/RPGGameModeBase.h"
#include "Gwangchon/GwangchonCart.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "NativeGameplayTags.h"
#include "Player/RPGPlayerState.h"
#include "PlayerClass/RPGPlayerClassComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGGameplayTags.h"
#include "Skill/RPGSkillDefinition.h"
#include "Skill/RPGSkillTargetingPolicy.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGPilgrimClassSkillAbility)

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Mercy, "Player.Ability.Skill.PilgrimCleric.Mercy");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_GuardianBell, "Player.Ability.Skill.PilgrimCleric.GuardianBell");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Judgment, "Player.Ability.Skill.PilgrimCleric.Judgment");

	const FName HealingAmount(TEXT("PilgrimHealing"));
	// All clerics refresh the same layer on a given recipient. Equipment layers remain independent.
	const FGuid BellLayer(0x44FA9F12, 0x59EA4940, 0xBD8BE6F6, 0x0AB5C283);
	constexpr float AidRadius = 600.f;

	struct FInvocation
	{
		FName Montage;
		FName Release;
		ERPGPilgrimVisual Visual;
		ERPGSupportBuff Buff;
	};

	const FInvocation* InvocationFor(FGameplayTag Tag)
	{
		static const TMap<FGameplayTag, FInvocation> Invocations = {
			{ TAG_Mercy, { TEXT("AM_FireZone"), TEXT("FireZoneRelease"), ERPGPilgrimVisual::Mercy, ERPGSupportBuff::Haste } },
			{ TAG_GuardianBell, { TEXT("AM_FrostWave"), TEXT("FrostWaveRelease"), ERPGPilgrimVisual::GuardianBell, ERPGSupportBuff::Protection } },
			{ TAG_Judgment, { TEXT("AM_IceSpear"), TEXT("IceSpearRelease"), ERPGPilgrimVisual::Judgment, ERPGSupportBuff::Valor } }
		};
		return Invocations.Find(Tag);
	}

	bool CanReceiveAid(ARPGPlayer& Caster, ARPGPlayer& Other, const AActor* MercyHit)
	{
		const auto* A = Caster.GetPlayerState<ARPGPlayerState>();
		const auto* B = Other.GetPlayerState<ARPGPlayerState>();
		if ((A && A->IsAuthenticatedIdentityRevoked()) || (B && B->IsAuthenticatedIdentityRevoked())) return false;
		if (MercyHit && AGwangchonCart::CanShareMercy(Caster, Other, MercyHit)) return true;
		if (Caster.GetNetMode() == NM_Standalone && (!A || !A->HasAuthenticatedCharacter())
			&& (!B || !B->HasAuthenticatedCharacter())) return true;

		// Session IDs alone can outlive a connection. Only aid the currently
		// possessed pawns of two confirmed participants in this instance.
		const auto* Mode = Caster.GetWorld()->GetAuthGameMode<ARPGGameModeBase>();
		return Mode && A && B && A != B && A->GetPawn() == &Caster && B->GetPawn() == &Other
			&& A->GetBackendDungeonSessionId() == B->GetBackendDungeonSessionId()
			&& Mode->HasConfirmedDungeonAdmission(A) && Mode->HasConfirmedDungeonAdmission(B);
	}

	// Include the caster even when the pawn's collision is disabled. Other players
	// must pass the same team, distance and cover checks used by combat queries.
	TArray<ARPGPlayer*> GatherRecipients(ARPGPlayer& Caster, const AActor* MercyHit)
	{
		TArray<ARPGPlayer*> Recipients{ &Caster };
		auto* Queries = Caster.GetWorld()->GetSubsystem<URPGHitQuerySubsystem>();
		FRPGHitQueryContext Query;
		Query.SourceActor = &Caster;
		Query.QueryTransform = Caster.GetActorTransform();
		Query.Profile.Shape.Type = ERPGHitQueryShape::Sphere;
		Query.Profile.Shape.Radius = AidRadius;
		Query.Profile.Filter.TeamRule = ERPGHitQueryTeamRule::FriendlyOnly;
		Query.Profile.Filter.TargetPointMode = ERPGHitQueryTargetPointMode::ActorOrigin;
		Query.Profile.Filter.bRequireLineOfSight = true;
		Query.Profile.Filter.BlockedTargetTags.AddTag(RPGGameplayTags::Shared_Status_Death);
		TArray<FRPGHitQueryResult> Allies;
		if (Queries && Queries->ExecuteHitQuery(Query, Allies))
		{
			for (const auto& Hit : Allies)
			{
				auto* Player = Cast<ARPGPlayer>(Hit.TargetActor);
				if (Player && CanReceiveAid(Caster, *Player, MercyHit) && FRPGApprovedHitContext(&Caster, Player).IsCurrent(&Caster, Player))
					Recipients.AddUnique(Player);
				if (Recipients.Num() == 4) break;
			}
		}
		return Recipients;
	}

	ARPGPlayer* MostInjured(const TArray<ARPGPlayer*>& Recipients)
	{
		float Lowest = 1.f;
		ARPGPlayer* Selected = nullptr;
		for (auto* Player : Recipients)
		{
			const auto* Stats = Player->GetRPGAbilitySystemComponent()->GetSet<URPGAttributeSet>();
			if (!Stats || !FMath::IsFinite(Stats->GetMaxHealth()) || Stats->GetMaxHealth() <= 0.f) continue;
			const float Fraction = Stats->GetCurrentHealth() / Stats->GetMaxHealth();
			if (Fraction > 0.f && Fraction < Lowest)
			{
				Lowest = Fraction;
				Selected = Player;
			}
		}
		return Selected;
	}

	bool Heal(ARPGPlayer& Source, ARPGPlayer& Recipient, float Fraction, ERPGPilgrimVisual Visual)
	{
		auto* From = Source.GetRPGAbilitySystemComponent();
		auto* To = Recipient.GetRPGAbilitySystemComponent();
		const auto* Stats = To->GetSet<URPGAttributeSet>();
		if (!Stats || !FRPGApprovedHitContext(&Source, &Recipient).IsCurrent(&Source, &Recipient)) return false;
		const float Before = Stats->GetCurrentHealth();
		const float Maximum = Stats->GetMaxHealth();
		if (!FMath::IsFinite(Maximum) || Before >= Maximum) return false;
		auto Spec = From->MakeOutgoingSpec(URPGPilgrimHealingEffect::StaticClass(), 1.f, From->MakeEffectContext());
		if (!Spec.IsValid()) return false;
		Spec.Data->SetSetByCallerMagnitude(HealingAmount, FMath::Min(Fraction * Maximum, Maximum - Before));
		From->ApplyGameplayEffectSpecToTarget(*Spec.Data, To);
		if (!IsValid(&Recipient) || !(Stats->GetCurrentHealth() > Before)) return false;
		if (auto* Feedback = Recipient.FindComponentByClass<URPGCombatReactionComponent>())
			Feedback->PresentPilgrimVisual(Visual);
		return true;
	}

	bool HasCompanionship(const ARPGPlayer& Player)
	{
		const auto* Skills = Player.FindComponentByClass<URPGPlayerSkillComponent>();
		const auto* Owner = Player.FindComponentByClass<URPGPlayerClassComponent>();
		auto* Identity = URPGPilgrimCompanionshipAbility::StaticClass();
		const auto* Grant = Player.GetRPGAbilitySystemComponent()->FindAbilitySpecFromClass(Identity);
		return Grant && Owner && Skills && Skills->IsClassIdentityUnlocked() && Owner->CanUseAbilitySpec(Grant->Handle, Identity);
	}
}

FText RPGSupportBuff::DescribeSkill(FGameplayTag Skill)
{
	const auto* Invocation = InvocationFor(Skill);
	if (!Invocation) return FText::GetEmpty();
	const auto Seconds = FText::AsNumber(Duration(Invocation->Buff));
	switch (Invocation->Buff)
	{
	case ERPGSupportBuff::Haste:
		return FText::Format(NSLOCTEXT("SupportBuff", "Haste", "적중 시 자신과 시야가 닿는 6m 이내 동료에게 신속 부여\n{0}초간 공격속도 +{1}%, 이동속도 +{2}%"),
			Seconds, FText::AsNumber(AttackSpeedPercent), FText::AsNumber(MoveSpeedPercent));
	case ERPGSupportBuff::Protection:
		return FText::Format(NSLOCTEXT("SupportBuff", "Protection", "보호막을 받은 대상에게 수호 부여\n{0}초간 방어력 +{1}%"),
			Seconds, FText::AsNumber(DefensePercent));
	case ERPGSupportBuff::Valor:
		return FText::Format(NSLOCTEXT("SupportBuff", "Valor", "적중 시 자신과 시야가 닿는 6m 이내 동료에게 용기 부여\n{0}초간 공격력 +{1}%, 치명타 확률 +{2}%p\n시전당 1중첩, 최대 {3}중첩. 다시 받으면 시간이 갱신됩니다."),
			Seconds, FText::AsNumber(AttackPercent), FText::AsNumber(CriticalPoints), FText::AsNumber(MaxValorStacks));
	default: return FText::GetEmpty();
	}
}

URPGPilgrimHealingEffect::URPGPilgrimHealingEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo& HealModifier = Modifiers.AddDefaulted_GetRef();
	HealModifier.Attribute = URPGAttributeSet::GetCurrentHealthAttribute();
	HealModifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Amount;
	Amount.DataName = HealingAmount;
	HealModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
}

URPGPilgrimCompanionshipAbility::URPGPilgrimCompanionshipAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
}

URPGPilgrimClassSkillAbility::URPGPilgrimClassSkillAbility()
{
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Player.Ability.Attack")));
	SetAssetTags(Tags);
}

bool URPGPilgrimClassSkillAbility::CanStartClassSkill(const FGameplayAbilityActorInfo& Info,
	ARPGPlayerWeapon& Weapon, UAnimMontage& Montage) const
{
	const auto* Player = Cast<ARPGPlayer>(Info.AvatarActor.Get());
	const auto* Skills = Player ? Player->FindComponentByClass<URPGPlayerSkillComponent>() : nullptr;
	const auto* Class = Skills ? Skills->GetPlayerClassDefinition() : nullptr;
	const auto* Invocation = SkillDefinition ? InvocationFor(SkillDefinition->SkillTag) : nullptr;
	if (!Class || Class->ClassId != TEXT("PilgrimCleric") || Weapon.GetWeaponType() != ERPGGladiatorWeaponType::Staff
		|| !Invocation || Montage.GetFName() != Invocation->Montage || Montage.HasRootMotion()
		|| Montage.SlotAnimTracks.Num() != 1 || Montage.SlotAnimTracks[0].SlotName != TEXT("UpperBodySlot")) return false;

	int32 Releases = 0;
	for (const auto& Event : Montage.Notifies)
	{
		const auto* Notify = Cast<UAnimNotify_PlayMontageNotify>(Event.Notify);
		if (!Notify || FName(*Notify->GetNotifyName_Implementation()) != Invocation->Release) continue;
		const float Time = Event.GetTriggerTime();
		if (!(Time > 0.f && Time < Montage.GetPlayLength())) return false;
		++Releases;
	}
	return Releases == 1;
}

void URPGPilgrimClassSkillAbility::OnClassMontageStarted()
{
	bReleased = false;
}

void URPGPilgrimClassSkillAbility::OnClassMontageNotify(FName NotifyName)
{
	if (bReleased || !IsClassCastCurrent()) return;
	const FGameplayTag Skill = GetCastSkillTag();
	const auto* Invocation = InvocationFor(Skill);
	auto* Caster = Cast<ARPGPlayer>(GetClassCaster());
	if (!Caster || !Invocation || NotifyName != Invocation->Release) return;

	bReleased = true;
	const uint64 Serial = GetSkillActivationSerial();
	const auto StillCasting = [this, Serial]() { return Serial == GetSkillActivationSerial() && IsClassCastCurrent(); };
	// Freeze the same origin as the server query before damage callbacks can move the caster.
	const auto Target = GetActiveSkillTargetResult();
	FTransform Origin = Target.HitQueryTransform;
	const bool bHasOrigin = !ActiveTargetingPolicy || ActiveTargetingPolicy->ResolveHitQueryTransform(Target, Origin);
	TArray<FRPGHitQueryResult> Applied;
	int32 Count = 0;
	FText Error;
	if (!ExecuteAuthorizedSkillDamage(DamageEffectClass, ActiveSkillSpec.BaseDamage, FGameplayTag(), Applied, Count, Error)
		|| Count < 1 || !StillCasting()) return;

	if (auto* Feedback = Caster->FindComponentByClass<URPGCombatReactionComponent>(); Feedback && bHasOrigin)
	{
		TArray<FVector_NetQuantize> Points;
		Points.Reserve(Applied.Num() + 1);
		Points.Emplace(Origin.GetLocation());
		for (const auto& Hit : Applied) Points.Emplace(Hit.QueryPoint);
		Feedback->PresentPilgrimVisual(Invocation->Visual, Points);
	}
	const auto Recipients = GatherRecipients(*Caster, Skill == TAG_Mercy && !Applied.IsEmpty() ? Applied[0].TargetActor.Get() : nullptr);
	TArray<FRPGApprovedHitContext, TInlineAllocator<4>> Lifetimes;
	for (auto* Player : Recipients) Lifetimes.Emplace(Caster, Player);
	if (Skill == TAG_Mercy)
	{
		auto* Wounded = MostInjured(Recipients);
		if (Wounded && Heal(*Caster, *Wounded, .08f, ERPGPilgrimVisual::Healing)
			&& Wounded != Caster && StillCasting() && HasCompanionship(*Caster))
			Heal(*Caster, *Caster, .04f, ERPGPilgrimVisual::Companionship);
	}
	// Resolve once per eligible player, even when a piercing or area attack hit several enemies.
	for (int32 Index = 0; Index < Recipients.Num() && StillCasting(); ++Index)
	{
		auto* Player = Recipients[Index];
		if (!IsValid(Player) || !Lifetimes[Index].IsCurrent(Caster, Player)) continue;
		if (Skill == TAG_GuardianBell)
		{
			if (auto* Shield = URPGShieldComponent::FindOrCreate(Player))
				Shield->GrantOrRefresh(BellLayer, .08f, 4.f, ERPGShieldStyle::Holy);
		}
		if (StillCasting() && Lifetimes[Index].IsCurrent(Caster, Player))
			RPGSupportBuff::Grant(*Caster, *Player, Invocation->Buff);
	}
}
