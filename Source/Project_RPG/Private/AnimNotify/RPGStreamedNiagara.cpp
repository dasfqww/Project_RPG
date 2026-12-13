#include "AnimNotify/RPGStreamedNiagara.h"

#include "Animation/AnimMontage.h"
#include "AnimNotify/RPGAnimNotify_CustomPlaySound.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

void GatherRPGMontagePresentation(const UAnimMontage* Montage, TSet<FSoftObjectPath>& Paths)
{
	if (!Montage) return;
	for (const auto& Event : Montage->Notifies)
	{
		const auto* Audio = Cast<URPGAnimNotify_CustomPlaySound>(Event.Notify);
		if (Audio && !Audio->Sound && !Audio->StreamedSound.IsNull())
			Paths.Add(Audio->StreamedSound.ToSoftObjectPath());
		const auto* Impact = Cast<URPGStreamedNiagaraImpact>(Event.Notify);
		if (Impact && !Impact->StreamedSystem.IsNull())
			Paths.Add(Impact->StreamedSystem.ToSoftObjectPath());
		const auto* Trail = Cast<URPGStreamedNiagaraTrail>(Event.NotifyStateClass);
		if (Trail && !Trail->StreamedSystem.IsNull())
			Paths.Add(Trail->StreamedSystem.ToSoftObjectPath());
	}
}

namespace
{
	UNiagaraSystem* ResolveSystem(USkeletalMeshComponent* Mesh, const TSoftObjectPtr<UNiagaraSystem>& System)
	{
		const auto* World = IsValid(Mesh) ? Mesh->GetWorld() : nullptr;
		// Never wait or replay late: the hit frame or the notify window may already be over.
		return World && !World->bIsTearingDown && World->GetNetMode() != NM_DedicatedServer ? System.Get() : nullptr;
	}
}

UFXSystemComponent* URPGStreamedNiagaraImpact::SpawnEffect(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation)
{
	auto* System = ResolveSystem(Mesh, StreamedSystem);
	if (!System || System->IsLooping()) return nullptr;

	// Reuse the engine's socket, rotation and absolute scale handling. Animation
	// notifies run on the game thread; never retain the resolved asset on the montage.
	check(IsInGameThread());
	TGuardValue<TObjectPtr<UNiagaraSystem>> ScopedTemplate(Template, System);
	return Super::SpawnEffect(Mesh, Animation);
}

UFXSystemComponent* URPGStreamedNiagaraTrail::SpawnEffect(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation) const
{
	auto* System = ResolveSystem(Mesh, StreamedSystem);
	if (!System || (!Mesh->DoesSocketExist(SocketName) && Mesh->GetBoneIndex(SocketName) == INDEX_NONE))
		return nullptr;

	// The parent handles tagging, curve/progress updates and end/interruption cleanup.
	FFXSystemSpawnParameters Params;
	Params.SystemTemplate = System;
	Params.AttachToComponent = Mesh;
	Params.AttachPointName = SocketName;
	Params.Location = LocationOffset;
	Params.Rotation = RotationOffset;
	Params.Scale = Scale;
	Params.LocationType = EAttachLocation::KeepRelativeOffset;
	Params.bAutoDestroy = !bDestroyAtEnd;
	auto* Component = UNiagaraFunctionLibrary::SpawnSystemAttachedWithParams(Params);
	if (Component && Animation && bApplyRateScaleAsTimeDilation)
		Component->SetCustomTimeDilation(Animation->RateScale);
	return Component;
}
