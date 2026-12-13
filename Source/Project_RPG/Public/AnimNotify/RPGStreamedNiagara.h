#pragma once

#include "CoreMinimal.h"
#include "AnimNotify_PlayNiagaraEffect.h"
#include "AnimNotifyState_TimedNiagaraEffect.h"
#include "RPGStreamedNiagara.generated.h"

class UAnimMontage;

// Collect only the cosmetics embedded in this montage. No ability or job lookup.
PROJECT_RPG_API void GatherRPGMontagePresentation(const UAnimMontage* Montage, TSet<FSoftObjectPath>& Paths);

UCLASS(meta = (DisplayName = "RPG Streamed Niagara Impact"))
class PROJECT_RPG_API URPGStreamedNiagaraImpact : public UAnimNotify_PlayNiagaraEffect
{
	GENERATED_BODY()
public:
	/** Keep the inherited hard Template empty. */
	UPROPERTY(EditAnywhere, Category = "AnimNotify")
	TSoftObjectPtr<UNiagaraSystem> StreamedSystem;

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation) override;
};

UCLASS(meta = (DisplayName = "RPG Streamed Niagara Trail"))
class PROJECT_RPG_API URPGStreamedNiagaraTrail : public UAnimNotifyState_TimedNiagaraEffectAdvanced
{
	GENERATED_BODY()
public:
	/** Keep the inherited hard Template empty. */
	UPROPERTY(EditAnywhere, Category = "NiagaraSystem")
	TSoftObjectPtr<UNiagaraSystem> StreamedSystem;

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation) const override;
};
