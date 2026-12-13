// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimNotify/RPGAnimNotify_CustomPlaySound.h"
#include "Manager/SoundManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"

void URPGAnimNotify_CustomPlaySound::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	UWorld* World = IsValid(MeshComp) ? MeshComp->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer || World->bIsTearingDown) return;
	const FVector Location = MeshComp->GetComponentLocation();
	if (auto* Cue = Sound ? Sound.Get() : StreamedSound.Get())
	{
		USoundManager::Get(MeshComp)->Play(Cue, Location);
		return;
	}
	if (StreamedSound.IsNull() || !World->IsGameWorld()) return;

	// A newly relevant peer may never have loaded the caster's job. Only stream this
	// cue and discard late audio instead of playing an impact in the next attack.
	const double Deadline = FPlatformTime::Seconds() + 0.15;
	UAssetManager::GetStreamableManager().RequestAsyncLoad(StreamedSound.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(MeshComp,
			[MeshComp, Location, Deadline, Origin = TWeakObjectPtr<UWorld>(World), Cue = StreamedSound]()
			{
				if (FPlatformTime::Seconds() > Deadline || !Origin.IsValid() || Origin->bIsTearingDown
					|| MeshComp->GetWorld() != Origin.Get() || !MeshComp->IsRegistered()) return;
				if (auto* Loaded = Cue.Get()) USoundManager::Get(MeshComp)->Play(Loaded, Location);
			}));
}
