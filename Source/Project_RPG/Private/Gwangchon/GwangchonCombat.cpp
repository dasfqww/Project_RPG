#include "GwangchonCart.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Combat/RPGAdditionalDebuffTypes.h"
#include "Combat/RPGCombatControlTypes.h"
#include "Component/Combat/PawnCombatComponent.h"
#include "Item/Weapon/RPGWeaponBase.h"
#include "GameplayEffectExtension.h"
#include "Navigation/PathFollowingComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Character/RPGNonPlayerCharacter.h"
#include "Character/RPGPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "RPGGameplayTags.h"

namespace
{
    ARPGPlayer* SourcePlayer(const FGameplayEffectSpec& Spec)
    {
        auto* ASC = Spec.GetContext().GetOriginalInstigatorAbilitySystemComponent();
        return ASC ? Cast<ARPGPlayer>(ASC->GetAvatarActor()) : nullptr;
    }
}

void AGwangchonCart::Observe(ARPGPlayer& Player)
{
    Observed.Add(&Player);
    auto* ASC = Player.GetAbilitySystemComponent();
    TWeakObjectPtr<ARPGPlayer> WeakPlayer(&Player);
    ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute())
        .AddWeakLambda(this, [this, WeakPlayer](const FOnAttributeChangeData& Change)
        {
            auto* P = WeakPlayer.Get();
            if (!P) return;
            if (Change.NewValue < Change.OldValue)
            {
                for (auto& T : Tasks)
                {
                    if (T.IsValid() && T->GetOwner() == P->GetController() && T->bWorking)
                    {
                        T->bInterrupted = true;
                        UE_LOG(LogTemp, Display, TEXT("Freight interrupted by hit"));
                    }
                }
            }
            else if (Change.NewValue > Change.OldValue && Change.GEModData &&
                FVector::DistSquared(P->GetActorLocation(), GetActorLocation()) < FMath::Square(2100.))
            {
                auto* Support = SourcePlayer(Change.GEModData->EffectSpec);
                if (Support != P) Help(Support, ECartHelp::Heal);
            }
        });
}

void AGwangchonCart::SpawnWave()
{
    ++State.Wave;
    const FVector Entry = State.Wave == 1 ? FVector(56880, 30, 180) : FVector(57960, -60, 180);
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    FNavLocation Ground;
    bool bProjected = Nav && Nav->ProjectPointToNavigation(Entry, Ground, FVector(200,200,400));
    if (!bProjected && Nav && State.Wave == 1)
    {
        Nav->Build();
        bProjected = Nav->ProjectPointToNavigation(Entry, Ground, FVector(200,200,400));
    }
    const FVector Spawn = bProjected ? Ground.Location + FVector(0,0,115) : Entry;
    auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Spawn, FVector(57100,400,90));
    UE_LOG(LogTemp, Display, TEXT("Freight wave=%d nav=%d complete=%d entry=%s"), State.Wave,
        bProjected, Path && Path->IsValid() && !Path->IsPartial(), *Spawn.ToString());
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    auto* NPC = Creature ? GetWorld()->SpawnActor<ARPGNonPlayerCharacter>(Creature, Spawn, FRotator(0,180,0), Params) : nullptr;
    if (!NPC)
    {
        SetPhase(ECartPhase::Delayed, Now());
        return;
    }
    NPC->SuppressDeathItemDrops();
    if (!NPC->GetController()) NPC->SpawnDefaultController();
    Pack.Add(NPC);
    ++State.Threats;
}

void AGwangchonCart::UpdatePack()
{
    for (int32 Index = Pack.Num()-1; Index >= 0; --Index)
    {
        auto* N = Pack[Index].Get();
        if (!N)
        {
            // Disappearance without a death receipt is never a kill.
            SetPhase(ECartPhase::Delayed, Now());
            return;
        }
        auto* ASC = N->GetAbilitySystemComponent();
        if (!ASC || !N->IsNPCStartUpDataReady()) continue;
        const auto* Stats = ASC->GetSet<URPGAttributeSet>();
        if (!Stats) continue;
        if (ASC->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death) || Stats->GetCurrentHealth() <= 0)
        {
            if (auto* Combat = N->GetPawnCombatComponent())
                for (auto* Weapon : Combat->GetRegisteredStartupWeapons())
                    if (IsValid(Weapon)) Weapon->SetLifeSpan(1.8f);
            N->SetLifeSpan(3.f);
            Pack.RemoveAtSwap(Index);
            --State.Threats;
            ForceNetUpdate();
            UE_LOG(LogTemp, Display, TEXT("Freight defeated remaining=%d"), State.Threats);
            continue;
        }
        if (!Ready.Contains(N))
        {
            Ready.Add(N);
            // Field variants only. A short greatsword combo leaves time to peel for a worker.
            ASC->SetNumericAttributeBase(URPGAttributeSet::GetAttackAttribute(), 4.f);
            // Only committed helpers count. A passer-by never makes a solo rescue harder.
            const float Life = State.Wave == 2 && State.Helpers.Num() >= 2 ? 185.f : 135.f;
            ASC->SetNumericAttributeBase(URPGAttributeSet::GetMaxHealthAttribute(), Life);
            ASC->SetNumericAttributeBase(URPGAttributeSet::GetCurrentHealthAttribute(), Life);
            UE_LOG(LogTemp, Display, TEXT("Freight ready hp=%.1f attack=%.1f"), Stats->GetCurrentHealth(), Stats->GetAttack());
            TWeakObjectPtr<ARPGNonPlayerCharacter> WeakNPC(N);
            ASC->OnGameplayEffectAppliedDelegateToSelf.AddWeakLambda(this,
                [this, WeakNPC, Health = Stats->GetCurrentHealth()](UAbilitySystemComponent* Target,
                    const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle) mutable
                {
                    if (!WeakNPC.IsValid() || !Pack.Contains(WeakNPC)) return;
                    auto* Victim = WeakNPC->GetAbilitySystemComponent();
                    const float Current = Victim->GetNumericAttribute(URPGAttributeSet::GetCurrentHealthAttribute());
                    if (Current < Health)
                    {
                        auto* Attacker = SourcePlayer(Spec);
                        Help(Attacker, ECartHelp::Damage);
                        // Pull the attacker off someone tying a load by landing a hit.
                        auto* Controller = Cast<AAIController>(WeakNPC->GetController());
                        auto* BB = Controller ? Controller->GetBlackboardComponent() : nullptr;
                        if (Attacker && BB && Attacker->GetDistanceTo(WeakNPC.Get()) < 1500)
                            for (auto& Task : Tasks)
                                if (Task.IsValid() && Task->bWorking && Task->Worker.Get() == BB->GetValueAsObject(TEXT("TargetActor")))
                                    BB->SetValueAsObject(TEXT("TargetActor"), Attacker);
                    }
                    if (const auto* Effect = Victim->GetActiveGameplayEffect(Handle); Effect && !Effect->bIsInhibited)
                    {
                        FGameplayTagContainer Tags;
                        Spec.GetAllGrantedTags(Tags);
                        if (Tags.HasTagExact(RPGCombatControl::StunTag()) ||
                            Tags.HasTagExact(RPGAdditionalDebuff::StatusTag(ERPGCombatEffectKind::Root)))
                            Help(SourcePlayer(Spec), ECartHelp::Control);
                    }
                    Health = Current;
                });
        }
        auto* AI = Cast<AAIController>(N->GetController());
        auto* Board = AI ? AI->GetBlackboardComponent() : nullptr;
        if (!Board) continue;
        auto* Current = Cast<ARPGPlayer>(Board->GetValueAsObject(TEXT("TargetActor")));
        ARPGPlayer* Next = nullptr;
        double Best = 2500.;
        for (auto& Entry : Observed)
        {
            auto* P = Entry.Get();
            if (!P || !P->IsPlayerControlled() || !P->GetAbilitySystemComponent() ||
                P->GetAbilitySystemComponent()->HasMatchingGameplayTag(RPGGameplayTags::Shared_Status_Death) ||
                FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) > 2100.) continue;
            const double D = N->GetDistanceTo(P);
            // Let a defender peel for a worker, but do not chase beyond the clearing.
            if (D > 2500.) continue;
            if (P == Current || D < Best)
            {
                Next = P;
                Best = D;
                if (Current == P) break;
            }
        }
        if (Next != Current)
        {
            Board->SetValueAsObject(TEXT("TargetActor"), Next);
            if (!Next) AI->StopMovement();
        }
        if (!Next && N->GetDistanceTo(this) > 1300 && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
            AI->MoveToLocation(FVector(57200,0,100));
    }
    if (State.Wave == 2 && State.Secured == 3 && Pack.IsEmpty())
    {
        if (bManaged) RequestRoad(TEXT("rescue"));
        else SetPhase(ECartPhase::Restored, Now());
    }
}
