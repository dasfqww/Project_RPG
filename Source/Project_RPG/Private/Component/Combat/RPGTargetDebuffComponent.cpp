#include "Component/Combat/RPGTargetDebuffComponent.h"

#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

URPGTargetDebuffComponent::URPGTargetDebuffComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = .1f;
}

void URPGTargetDebuffComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(GetOwner() && GetOwner()->HasAuthority());
	RefreshFromAuthority();
}

void URPGTargetDebuffComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	UnbindASC();
	Super::EndPlay(Reason);
}

void URPGTargetDebuffComponent::UnbindASC()
{
	if (auto* ASC = ObservedASC.Get())
	{
		ASC->OnActiveGameplayEffectAddedDelegateToSelf.Remove(AddedHandle);
		ASC->OnAnyGameplayEffectRemovedDelegate().Remove(RemovedHandle);
	}
	ObservedASC.Reset(); AddedHandle.Reset(); RemovedHandle.Reset();
}

void URPGTargetDebuffComponent::ObserveASC(UAbilitySystemComponent* ASC)
{
	if (ObservedASC.Get() == ASC) return;
	UnbindASC();
	if (!IsValid(ASC)) return;
	ObservedASC = ASC;
	AddedHandle = ASC->OnActiveGameplayEffectAddedDelegateToSelf.AddUObject(this, &ThisClass::OnEffectAdded);
	RemovedHandle = ASC->OnAnyGameplayEffectRemovedDelegate().AddUObject(this, &ThisClass::OnEffectRemoved);
}

void URPGTargetDebuffComponent::OnEffectAdded(UAbilitySystemComponent*, const FGameplayEffectSpec&, FActiveGameplayEffectHandle)
{
	SetComponentTickEnabled(true);
}

void URPGTargetDebuffComponent::OnEffectRemoved(const FActiveGameplayEffect&)
{
	SetComponentTickEnabled(true);
}

void URPGTargetDebuffComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Snapshot);
}

void URPGTargetDebuffComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	RefreshFromAuthority();
}

void URPGTargetDebuffComponent::RefreshFromAuthority()
{
	AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (!IsValid(Owner) || !Owner->HasAuthority() || !World) return;
	auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner, true);
	ObserveASC(ASC);
	TArray<FRPGTargetDebuffEntry> Next;
	// GAS end times on authority are already on the server's world clock.
	for (const auto& Item : RPGDebuffPresentation::Read(ASC, World->GetTimeSeconds()))
	{
		auto& Entry = Next.AddDefaulted_GetRef();
		Entry.Kind = uint8(Item.Kind);
		Entry.StackCount = Item.StackCount;
		Entry.bTimed = Item.bTimed;
		Entry.EndServerTime = Item.EndWorldTime;
		Entry.DurationSeconds = Item.DurationSeconds;
	}
	// Do not replicate ticking countdown values. Only real membership, stack, or deadline changes.
	if (Next != Snapshot)
	{
		Snapshot = MoveTemp(Next);
		Owner->ForceNetUpdate();
	}
	// Idle NPCs should not scan ASC every 100ms. Any add/remove wakes the observer;
	// while a GE exists, keep sampling inhibition/stack/deadline changes as before.
	SetComponentTickEnabled(!ASC || !ASC->GetActiveEffects(FGameplayEffectQuery()).IsEmpty());
}

TArray<FRPGHUDDebuff> URPGTargetDebuffComponent::ReadPresentation() const
{
	TArray<FRPGHUDDebuff> Out;
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !IsValid(Owner) || Owner->IsActorBeingDestroyed()) return Out;
	const auto* Clock = World->GetGameState();
	// On clients, wait for the GameState clock rather than assuming local time is server time.
	if (!Clock && !Owner->HasAuthority()) return Out;
	const double Now = Clock ? Clock->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	if (!FMath::IsFinite(Now)) return Out;
	for (const auto& Entry : Snapshot)
	{
		if (Entry.Kind >= uint8(ERPGHUDDebuffKind::Count) || Entry.StackCount <= 0) continue;
		const double Left = Entry.bTimed ? Entry.EndServerTime - Now : 0.;
		if (Entry.bTimed && (!FMath::IsFinite(Left) || Left <= 0.)) continue;
		FRPGHUDDebuff& Item = Out.AddDefaulted_GetRef();
		Item.Kind = ERPGHUDDebuffKind(Entry.Kind);
		Item.StackCount = Entry.StackCount;
		Item.bTimed = Entry.bTimed;
		Item.RemainingSeconds = Left;
		Item.EndWorldTime = Entry.EndServerTime;
		Item.DurationSeconds = Entry.DurationSeconds;
	}
	return Out;
}
