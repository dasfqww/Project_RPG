#include "RPGDynamicSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/DateTime.h"
#include "Net/UnrealNetwork.h"

ARPGDynamicSky::ARPGDynamicSky()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(1.0f);
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	PrimaryActorTick.TickInterval = 0.05f;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SkyRoot")));
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->SetAtmosphereSunLightIndex(0);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(RootComponent);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->SetAtmosphereSunLight(true);
	Moon->SetAtmosphereSunLightIndex(1);
	Moon->SetLightColor(FLinearColor(0.61f, 0.75f, 1.0f));
	Moon->SetLightSourceAngle(0.52f);

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);
	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SetRealTimeCapture(true);
	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);
	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	HeightFog->SetupAttachment(RootComponent);
	HeightFog->SetFogDensity(0.008f);
	NightExposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("NightExposure"));
	NightExposure->SetupAttachment(RootComponent);
	NightExposure->bUnbound = true;
	NightExposure->Priority = -1.0f;
	NightExposure->BlendWeight = 0.0f;
	NightExposure->Settings.bOverride_AutoExposureBias = true;
	NightExposure->Settings.AutoExposureBias = -3.0f;
}

void ARPGDynamicSky::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (GetNetMode() != NM_DedicatedServer)
	{
		ApplyLighting(GetTimeOfDayHours());
	}
}

void ARPGDynamicSky::BeginPlay()
{
	if (HasAuthority())
	{
		InitializeClockIfNeeded(GetServerSeconds());
	}
	RefreshClockPresentation();
	Super::BeginPlay();
}

void ARPGDynamicSky::InitializeClockIfNeeded(double ServerSeconds)
{
	if (Clock.AnchorServerSeconds >= 0.0)
	{
		return;
	}

	Clock.AnchorServerSeconds = ServerSeconds;
	Clock.CycleSeconds = FMath::Max(0.0f, DayLengthMinutes) * 60.0;
	double Hour = InitialHour;
	if (bAlignStartToUtc && Clock.CycleSeconds > 0.0)
	{
		const double UtcSeconds = (FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalSeconds();
		Hour += (FMath::Fmod(UtcSeconds, Clock.CycleSeconds) / Clock.CycleSeconds) * 24.0;
	}
	Clock.AnchorHour = FRPGSkyClock::WrapHours(Hour);
}

double ARPGDynamicSky::GetServerSeconds() const
{
	const UWorld* World = GetWorld();
	if (World)
	{
		if (const AGameStateBase* GameState = World->GetGameState())
		{
			return GameState->GetServerWorldTimeSeconds();
		}
		return World->GetTimeSeconds();
	}
	return 0.0;
}

double ARPGDynamicSky::GetTimeOfDayHours() const
{
	return Clock.AnchorServerSeconds >= 0.0 ? Clock.HourAt(GetServerSeconds()) : FRPGSkyClock::WrapHours(InitialHour);
}

float ARPGDynamicSky::GetCurrentDayLengthMinutes() const
{
	return Clock.AnchorServerSeconds >= 0.0 ? static_cast<float>(Clock.CycleSeconds / 60.0) : DayLengthMinutes;
}

void ARPGDynamicSky::SetTimeOfDayHours(double Hours)
{
	if (HasAuthority() && FMath::IsFinite(Hours))
	{
		const double Now = GetServerSeconds();
		InitializeClockIfNeeded(Now);
		SetClock(Hours, Now, Clock.CycleSeconds);
	}
}

void ARPGDynamicSky::SetDayLengthMinutes(float Minutes)
{
	if (HasAuthority() && FMath::IsFinite(Minutes) && Minutes >= 0.0f)
	{
		const double Now = GetServerSeconds();
		InitializeClockIfNeeded(Now);
		SetClock(Clock.HourAt(Now), Now, Minutes * 60.0);
	}
}

void ARPGDynamicSky::SetClock(double Hour, double ServerSeconds, double CycleSeconds)
{
	Clock.AnchorHour = FRPGSkyClock::WrapHours(Hour);
	Clock.AnchorServerSeconds = ServerSeconds;
	Clock.CycleSeconds = CycleSeconds;
	ForceNetUpdate();
	RefreshClockPresentation();
}

void ARPGDynamicSky::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARPGDynamicSky, Clock);
}

void ARPGDynamicSky::OnRep_Clock()
{
	RefreshClockPresentation();
}

void ARPGDynamicSky::RefreshClockPresentation()
{
	const bool bShowSky = GetNetMode() != NM_DedicatedServer;
	SetActorTickEnabled(bShowSky && Clock.CycleSeconds > 0.0);
	if (bShowSky)
	{
		ApplyLighting(GetTimeOfDayHours());
	}
}

void ARPGDynamicSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyLighting(GetTimeOfDayHours());
}

void ARPGDynamicSky::ApplyLighting(double Hour)
{
	// Light rays point down at noon. Using the same angle through midnight keeps the orbit continuous.
	const double Angle = (Hour - 6.0) * 15.0;
	const FVector SunRay = FRotator(0.0, 0.0, OrbitTiltDegrees).RotateVector(FRotator(-Angle, 0.0, 0.0).Vector());
	Sun->SetRelativeRotation(SunRay.Rotation());
	Moon->SetRelativeRotation((-SunRay).Rotation());

	const float Height = -Sun->GetForwardVector().Z;
	const float SunWeight = FMath::SmoothStep(-0.12f, 0.16f, Height);
	const float MoonWeight = FMath::SmoothStep(-0.08f, 0.16f, -Height);
	Sun->SetIntensity(SunIntensity * SunWeight);
	Moon->SetIntensity(MoonIntensity * MoonWeight);
	Sun->SetForwardShadingPriority(Height >= 0.0f ? 1 : 0);
	Moon->SetForwardShadingPriority(Height < 0.0f ? 1 : 0);

	const float Daylight = FMath::SmoothStep(-0.15f, 0.25f, Height);
	NightExposure->BlendWeight = 1.0f - Daylight;
	const FLinearColor NightFog(0.008f, 0.013f, 0.03f);
	const FLinearColor DayFog(0.45f, 0.58f, 0.72f);
	HeightFog->SetFogInscatteringColor(FMath::Lerp(NightFog, DayFog, Daylight));
}
