#include "RPGSkyRainComponent.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"
#include "Sound/SoundBase.h"

URPGSkyRainComponent::URPGSkyRainComponent()
	: RainLoop(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/SW_RainLoop.SW_RainLoop")))
	, RainMaterial(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/M_RainStreaks.M_RainStreaks")))
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
	PrimaryComponentTick.TickInterval = 0.1f;
}

void URPGSkyRainComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		// Load after the view's shader platform is initialized, including uncooked Standalone Play.
		if (UMaterialInterface* Material = RainMaterial.LoadSynchronous())
		{
			RainInstance = UMaterialInstanceDynamic::Create(Material, this);
			RainInstance->SetScalarParameterValue(TEXT("RainAmount"), 1.0f);
		}
		if (RainVolume > 0.0f && GetWorld()->AllowAudioPlayback() && GetWorld()->GetAudioDeviceRaw())
		{
			RainAudio = UGameplayStatics::CreateSound2D(this, RainLoop.LoadSynchronous(), 1.0f, 1.0f, 0.0f, nullptr, false, false);
			if (RainAudio)
			{
				RainAudio->bIsUISound = false;
				RainAudio->bStopWhenOwnerDestroyed = true;
				RainAudio->bEnableLowPassFilter = true;
				SetComponentTickEnabled(RainWeight > 0.0f);
			}
		}
	}
}

void URPGSkyRainComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RainAudio)
	{
		RainAudio->Stop();
		RainAudio->DestroyComponent();
		RainAudio = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void URPGSkyRainComponent::OnRegister()
{
	Super::OnRegister();
	if (GetWorld()->IsGameWorld() && GetNetMode() != NM_DedicatedServer)
	{
		Settings.AddBlendable(this, 1.0f);
		GetWorld()->AddPostProcessVolume(this);
	}
}

void URPGSkyRainComponent::OnUnregister()
{
	if (RainAudio && RainAudio->IsPlaying())
	{
		RainAudio->Stop();
	}
	GetWorld()->RemovePostProcessVolume(this);
	Settings.RemoveBlendable(this);
	CameraShelters.Reset();
	Super::OnUnregister();
}

FPostProcessVolumeProperties URPGSkyRainComponent::GetProperties() const
{
	FPostProcessVolumeProperties Result{};
	Result.Settings = &Settings;
	Result.bIsEnabled = RainInstance && RainWeight > 0.0f;
	Result.bIsUnbound = true;
	Result.BlendWeight = RainWeight;
	return Result;
}

bool URPGSkyRainComponent::EncompassesPoint(FVector Point, float SphereRadius, float* OutDistanceToPoint)
{
	if (OutDistanceToPoint)
	{
		*OutDistanceToPoint = 0.0f;
	}
	return true;
}

void URPGSkyRainComponent::SetRainAmount(float Amount)
{
	RainWeight = FMath::Clamp(Amount, 0.0f, 1.0f);
	if (RainAudio)
	{
		SetComponentTickEnabled(RainWeight > 0.0f);
		if (RainWeight == 0.0f && RainAudio->IsPlaying())
		{
			RainAudio->Stop();
		}
	}
	if (RainWeight == 0.0f && !CameraShelters.IsEmpty())
	{
		CameraShelters.Reset();
	}
}

bool URPGSkyRainComponent::IsSheltered(const FVector& Location, const APlayerController* Controller) const
{
	if (ShelterTraceHeight <= 0.0f)
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SkyRainShelter), false, GetOwner());
	if (Controller)
	{
		Query.AddIgnoredActor(Controller->GetPawn());
		Query.AddIgnoredActor(Controller->GetViewTarget());
	}
	return GetWorld()->LineTraceTestByChannel(Location, Location + FVector::UpVector * ShelterTraceHeight, ShelterTraceChannel, Query);
}

void URPGSkyRainComponent::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (!RainAudio || RainWeight <= 0.0f)
	{
		return;
	}
	const UWorld* World = GetWorld();
	const UGameInstance* Game = World->GetGameInstance();
	const APlayerController* Controller = Game ? Game->GetFirstLocalPlayerController(World) : nullptr;
	if (!Controller)
	{
		if (RainAudio->IsPlaying())
		{
			RainAudio->Stop();
		}
		return;
	}

	FVector Location, Front, Right;
	Controller->GetAudioListenerPosition(Location, Front, Right);
	const float TargetExposure = IsSheltered(Location, Controller) ? 0.0f : 1.0f;
	const bool bPlaying = RainAudio->IsPlaying();
	ListenerExposure = bPlaying ? FMath::FInterpConstantTo(ListenerExposure, TargetExposure, DeltaSeconds, 2.5f) : TargetExposure;
	const float Volume = RainVolume * RainWeight * FMath::Lerp(ShelteredVolumeMultiplier, 1.0f, ListenerExposure);
	if (RainAudio->VolumeMultiplier != Volume)
	{
		RainAudio->SetVolumeMultiplier(Volume);
	}
	const float Cutoff = FMath::Lerp(1500.0f, 20000.0f, ListenerExposure);
	if (RainAudio->LowPassFilterFrequency != Cutoff)
	{
		// The setter updates the active voice. Play() reads the component field for a new voice.
		RainAudio->LowPassFilterFrequency = Cutoff;
		RainAudio->SetLowPassFilterFrequency(Cutoff);
	}
	if (!bPlaying)
	{
		RainAudio->Play();
	}
}

void URPGSkyRainComponent::OverrideBlendableSettings(FSceneView& View, float Weight) const
{
	if (!RainInstance || !View.State || View.bIsSceneCapture || View.bIsReflectionCapture || View.bIsPlanarReflection || !IsInGameThread())
	{
		return;
	}

	if (ShelterTraceHeight > 0.0f)
	{
		const UWorld* World = GetWorld();
		const double Now = World->GetTimeSeconds();
		const FVector Camera = View.ViewMatrices.GetViewOrigin();
		FShelterSample& Sample = CameraShelters.FindOrAdd(View.PlayerIndex);
		const bool bNewView = Sample.LastTrace < 0.0 || Now < Sample.LastView ||
			FVector::DistSquared(Camera, Sample.Location) > FMath::Square(350.0);
		if (bNewView || Now - Sample.LastTrace >= 0.15)
		{
			const UGameInstance* Game = World->GetGameInstance();
			const ULocalPlayer* Player = Game ? Game->FindLocalPlayerFromControllerId(View.PlayerIndex) : nullptr;
			Sample.bCovered = IsSheltered(Camera, Player ? Player->GetPlayerController(World) : nullptr);
			Sample.Location = Camera;
			Sample.LastTrace = Now;
		}
		const float Target = Sample.bCovered ? 0.0f : 1.0f;
		Sample.Exposure = bNewView ? Target : FMath::FInterpConstantTo(Sample.Exposure, Target, static_cast<float>(Now - Sample.LastView), 5.0f);
		Sample.LastView = Now;
		Weight *= Sample.Exposure;
	}
	if (Weight > 0.0f)
	{
		RainInstance->OverrideBlendableSettings(View, Weight);
	}
}
