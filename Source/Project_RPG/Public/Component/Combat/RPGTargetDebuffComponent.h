#pragma once

#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "UI/Debuffs/RPGDebuffPresentation.h"
#include "RPGTargetDebuffComponent.generated.h"

class UAbilitySystemComponent;
struct FGameplayEffectSpec;
struct FActiveGameplayEffect;

/** Presentation-only projection of the authoritative ASC, not replicated GameplayEffects. */
USTRUCT()
struct FRPGTargetDebuffEntry
{
	GENERATED_BODY()
	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() int32 StackCount = 0;
	UPROPERTY() double EndServerTime = 0.;
	UPROPERTY() double DurationSeconds = 0.;
	UPROPERTY() bool bTimed = false;

	bool operator==(const FRPGTargetDebuffEntry& Other) const
	{
		return Kind == Other.Kind && StackCount == Other.StackCount && EndServerTime == Other.EndServerTime
			&& DurationSeconds == Other.DurationSeconds && bTimed == Other.bTimed;
	}
};

/** Opt-in target HUD feed for Minimal-mode ASC actors. Never applies or removes an effect. */
UCLASS()
class PROJECT_RPG_API URPGTargetDebuffComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URPGTargetDebuffComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	/** Rebuild only on authority; useful for immediate observation and normal server ticks. */
	void RefreshFromAuthority();
	TArray<FRPGHUDDebuff> ReadPresentation() const;
	const TArray<FRPGTargetDebuffEntry>& GetSnapshot() const { return Snapshot; }
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void ObserveASC(UAbilitySystemComponent* ASC);
	void UnbindASC();
	void OnEffectAdded(UAbilitySystemComponent*, const FGameplayEffectSpec&, FActiveGameplayEffectHandle);
	void OnEffectRemoved(const FActiveGameplayEffect&);
	TWeakObjectPtr<UAbilitySystemComponent> ObservedASC;
	FDelegateHandle AddedHandle, RemovedHandle;
	UPROPERTY(Replicated) TArray<FRPGTargetDebuffEntry> Snapshot;
};
