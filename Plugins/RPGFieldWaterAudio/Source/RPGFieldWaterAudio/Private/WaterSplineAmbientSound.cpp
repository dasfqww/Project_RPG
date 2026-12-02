#include "WaterSplineAmbientSound.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundAttenuation.h"
#include "WaterBodyActor.h"
#include "WaterSplineComponent.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, RPGFieldWaterAudio)

AWaterSplineAmbientSound::AWaterSplineAmbientSound(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	PrimaryActorTick.TickInterval = 0.05f;
	GetAudioComponent()->SetAutoActivate(false);
}

void AWaterSplineAmbientSound::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UAudioComponent* Audio = GetAudioComponent();
	const FSoundAttenuationSettings* Attenuation = Audio->GetAttenuationSettingsToApply();
	const UWaterSplineComponent* Spline = IsValid(WaterBody) ? WaterBody->GetWaterSpline() : nullptr;
	const UGameInstance* GameInstance = GetGameInstance();
	FVector ClosestPoint = FVector::ZeroVector;
	double ClosestDistanceSq = TNumericLimits<double>::Max();
	if (Spline && Attenuation && GameInstance)
	{
		for (const ULocalPlayer* Player : GameInstance->GetLocalPlayers())
		{
			const APlayerController* Controller = Player ? Player->GetPlayerController(GetWorld()) : nullptr;
			if (!Controller)
			{
				continue;
			}

			FVector Listener, Front, Right;
			if (!Controller->GetAudioListenerAttenuationOverridePosition(Listener))
			{
				Controller->GetAudioListenerPosition(Listener, Front, Right);
			}
			const FVector Point = Spline->FindLocationClosestToWorldLocation(Listener, ESplineCoordinateSpace::World);
			const double DistanceSq = FVector::DistSquared(Listener, Point);
			if (DistanceSq < ClosestDistanceSq)
			{
				ClosestPoint = Point;
				ClosestDistanceSq = DistanceSq;
			}
		}
	}

	if (Attenuation && ClosestDistanceSq < FMath::Square(double(Attenuation->GetMaxDimension())))
	{
		SetActorLocation(ClosestPoint);
		if (!Audio->IsPlaying())
		{
			Audio->Play();
		}
	}
	else if (Audio->IsPlaying())
	{
		Audio->Stop();
	}
}
