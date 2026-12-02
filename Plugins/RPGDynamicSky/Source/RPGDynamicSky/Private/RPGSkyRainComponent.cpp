#include "RPGSkyRainComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"

URPGSkyRainComponent::URPGSkyRainComponent()
	: RainMaterial(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/M_RainStreaks.M_RainStreaks")))
{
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
	}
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
	if (RainWeight == 0.0f && !CameraShelters.IsEmpty())
	{
		CameraShelters.Reset();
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
			FCollisionQueryParams Query(SCENE_QUERY_STAT(SkyRainShelter), false, GetOwner());
			if (const UGameInstance* Game = World->GetGameInstance())
			{
				if (const ULocalPlayer* Player = Game->FindLocalPlayerFromControllerId(View.PlayerIndex))
				{
					if (const APlayerController* Controller = Player->GetPlayerController(World))
					{
						Query.AddIgnoredActor(Controller->GetPawn());
						Query.AddIgnoredActor(Controller->GetViewTarget());
					}
				}
			}
			Sample.bCovered = World->LineTraceTestByChannel(Camera, Camera + FVector::UpVector * ShelterTraceHeight, ShelterTraceChannel, Query);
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
