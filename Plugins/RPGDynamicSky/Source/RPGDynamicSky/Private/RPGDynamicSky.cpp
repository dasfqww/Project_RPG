#include "RPGDynamicSky.h"
#include "RPGSkyRainComponent.h"
#include "RPGSkySnowComponent.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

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
	Rain = CreateDefaultSubobject<URPGSkyRainComponent>(TEXT("Rain"));
	Lightning = CreateDefaultSubobject<URPGSkyLightningComponent>(TEXT("Lightning"));
	Snow = CreateDefaultSubobject<URPGSkySnowComponent>(TEXT("Snow"));
}

void ARPGDynamicSky::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (GetNetMode() != NM_DedicatedServer)
	{
		const bool bGameWorld = GetWorld() && GetWorld()->IsGameWorld();
		ApplyLighting(GetTimeOfDayHours(), bGameWorld ? GetOvercastAmount() : 0.0f);
	}
}

void ARPGDynamicSky::BeginPlay()
{
	if (HasAuthority())
	{
		const double Now = GetServerSeconds();
		InitializeClockIfNeeded(Now);
		InitializeWeatherIfNeeded(Now);
		ScheduleWeatherCompletion(Now);
	}
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		Lightning->ReceiveStrikes(RecentLightning, GetServerSeconds());
	}
	// BeginPlay registers the actor tick. Apply the clock and weather after registration.
	RefreshPresentation();
}

void ARPGDynamicSky::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(WeatherCompletionTimer);
	GetWorldTimerManager().ClearTimer(LightningTimer);
	ApplyWeatherOverrides(0.0f);
	Rain->SetRainAmount(0.0f);
	Super::EndPlay(EndPlayReason);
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
	RefreshPresentation();
}

float ARPGDynamicSky::GetOvercastAmount() const
{
	return GetOvercastAmountAt(GetServerSeconds());
}

float ARPGDynamicSky::GetOvercastAmountAt(double ServerSeconds) const
{
	return Weather.StartServerSeconds < 0.0 ? FRPGSkyWeatherTransition::AmountFor(InitialWeather) : Weather.AmountAt(ServerSeconds);
}

float ARPGDynamicSky::GetRainAmount() const
{
	return GetRainAmountAt(GetServerSeconds());
}

float ARPGDynamicSky::GetRainAmountAt(double ServerSeconds) const
{
	return Weather.StartServerSeconds < 0.0 ? FRPGSkyWeatherTransition::RainFor(InitialWeather) : Weather.RainAt(ServerSeconds);
}

float ARPGDynamicSky::GetSnowAmount() const
{
	return Weather.StartServerSeconds < 0.0 ? FRPGSkyWeatherTransition::SnowFor(InitialWeather, DefaultSnowfallIntensity) : Weather.SnowAt(GetServerSeconds());
}

float ARPGDynamicSky::GetSnowCover() const
{
	return Weather.SnowCoverAt(GetServerSeconds());
}

void ARPGDynamicSky::InitializeWeatherIfNeeded(double Now)
{
	if (Weather.StartServerSeconds < 0.0)
	{
		Weather.StartServerSeconds = Now;
		Weather.SnowIntensity = FRPGSkyWeatherTransition::SnowFor(InitialWeather, DefaultSnowfallIntensity);
		Weather.Target = InitialWeather == ERPGSkyWeather::Snow && Weather.SnowIntensity == 0.0f ? ERPGSkyWeather::Overcast : InitialWeather;
		Weather.BuildUpSeconds = SnowBuildUpSeconds;
		Weather.MeltSeconds = SnowMeltSeconds;
	}
}

void ARPGDynamicSky::SetWeather(ERPGSkyWeather Preset, float TransitionSeconds)
{
	SetWeatherTarget(Preset, TransitionSeconds, Preset == ERPGSkyWeather::Snow ? DefaultSnowfallIntensity : 0.0f);
}

void ARPGDynamicSky::SetSnowfallIntensity(float Intensity, float TransitionSeconds)
{
	SetWeatherTarget(ERPGSkyWeather::Snow, TransitionSeconds, Intensity);
}

void ARPGDynamicSky::SetWeatherTarget(ERPGSkyWeather Preset, float TransitionSeconds, float SnowIntensity)
{
	if (!HasAuthority() || !GetWorld() || !GetWorld()->IsGameWorld() || !FMath::IsFinite(TransitionSeconds) || TransitionSeconds < 0.0f || !FMath::IsFinite(SnowIntensity) ||
		(Preset != ERPGSkyWeather::Clear && Preset != ERPGSkyWeather::Overcast && Preset != ERPGSkyWeather::Rain && Preset != ERPGSkyWeather::Snow))
	{
		return;
	}

	SnowIntensity = FMath::Clamp(SnowIntensity, 0.0f, 1.0f);
	if (Preset == ERPGSkyWeather::Snow && SnowIntensity == 0.0f)
	{
		Preset = ERPGSkyWeather::Overcast;
	}
	const double Now = GetServerSeconds();
	InitializeWeatherIfNeeded(Now);
	if (Weather.Target == Preset && (Preset != ERPGSkyWeather::Snow || Weather.SnowIntensity == SnowIntensity) &&
		(TransitionSeconds > 0.0f || !Weather.IsActiveAt(Now)))
	{
		return;
	}

	Weather.Retarget(Preset, TransitionSeconds, Now, Preset == ERPGSkyWeather::Snow ? SnowBuildUpSeconds : SnowMeltSeconds, SnowIntensity);
	ScheduleWeatherCompletion(Now);
	ForceNetUpdate();
	RefreshPresentation();
}

void ARPGDynamicSky::ScheduleWeatherCompletion(double ServerSeconds)
{
	if (Weather.IsActiveAt(ServerSeconds))
	{
		const float Remaining = static_cast<float>(Weather.StartServerSeconds + Weather.DurationSeconds - ServerSeconds);
		GetWorldTimerManager().SetTimer(WeatherCompletionTimer, this, &ARPGDynamicSky::FinishWeatherTransition, Remaining, false);
	}
	else
	{
		GetWorldTimerManager().ClearTimer(WeatherCompletionTimer);
		Weather.Finish();
	}
	UpdateLightningSchedule();
}

void ARPGDynamicSky::FinishWeatherTransition()
{
	Weather.Finish();
	UpdateLightningSchedule();
	ForceNetUpdate();
	RefreshPresentation();
}

void ARPGDynamicSky::UpdateLightningSchedule()
{
	if (Weather.Target != ERPGSkyWeather::Rain && GetRainAmount() <= 0.0f)
	{
		GetWorldTimerManager().ClearTimer(LightningTimer);
	}
	else if (!GetWorldTimerManager().TimerExists(LightningTimer))
	{
		const float MinSeconds = FMath::Max(1.0f, Lightning->StrikeInterval.Min);
		const float MaxSeconds = FMath::Max(MinSeconds, Lightning->StrikeInterval.Max);
		GetWorldTimerManager().SetTimer(LightningTimer, this, &ARPGDynamicSky::TryRainLightning, FMath::FRandRange(MinSeconds, MaxSeconds), false);
	}
}

void ARPGDynamicSky::TryRainLightning()
{
	// Release this one-shot's handle before arming the next opportunity from inside its callback.
	GetWorldTimerManager().ClearTimer(LightningTimer);
	const float RainAmount = GetRainAmount();
	if (RainAmount > 0.0f && (RainAmount >= 1.0f || FMath::FRand() < RainAmount))
	{
		const double Azimuth = FMath::FRand() * UE_TWO_PI;
		const float Range = FMath::FRandRange(55000.0f, 125000.0f);
		const FVector Offset(Range * FMath::Cos(Azimuth), Range * FMath::Sin(Azimuth), FMath::FRandRange(27000.0f, 45000.0f));
		TriggerLightningAtLocation(GetActorLocation() + Offset, FMath::FRand() < 0.7f);
	}
	UpdateLightningSchedule();
}

void ARPGDynamicSky::TriggerLightningAtLocation(FVector CloudLocation, bool bShowBolt)
{
	if (!HasAuthority() || !HasActorBegunPlay() || CloudLocation.ContainsNaN())
	{
		return;
	}
	// Give replication a short head start. A client arriving later samples only the remaining presentation.
	const double Now = GetServerSeconds();
	const double When = Now + 0.45;
	if (!RecentLightning.IsEmpty() && When - RecentLightning.Last().ServerSeconds < 1.0)
	{
		return;
	}
	RecentLightning.RemoveAll([Now](const FRPGSkyLightningStrike& Old)
	{
		return Now - Old.ServerSeconds >= FRPGSkyLightningStrike::Lifetime;
	});
	FRPGSkyLightningStrike& Strike = RecentLightning.AddDefaulted_GetRef();
	Strike.ServerSeconds = When;
	Strike.Offset = CloudLocation - GetActorLocation();
	Strike.Pattern = static_cast<uint8>(FMath::RandHelper(8));
	Strike.bShowBolt = bShowBolt;
	UE_LOG(LogRPGSkyLightning, Verbose, TEXT("Issued strike %.3f offset=%s pattern=%u bolt=%d"),
		When, *Strike.Offset.ToCompactString(), Strike.Pattern, Strike.bShowBolt);
	ForceNetUpdate();
	OnRep_Lightning();
}

void ARPGDynamicSky::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARPGDynamicSky, Clock);
	DOREPLIFETIME(ARPGDynamicSky, Weather);
	DOREPLIFETIME(ARPGDynamicSky, RecentLightning);
}

void ARPGDynamicSky::OnRep_Clock()
{
	RefreshPresentation();
}

void ARPGDynamicSky::OnRep_Weather()
{
	RefreshPresentation();
}

void ARPGDynamicSky::OnRep_Lightning()
{
	if (HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer)
	{
		Lightning->ReceiveStrikes(RecentLightning, GetServerSeconds());
		RefreshPresentation();
	}
}

void ARPGDynamicSky::RefreshPresentation()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}

	const double Now = GetServerSeconds();
	const bool bGameWorld = GetWorld() && GetWorld()->IsGameWorld();
	const float Overcast = bGameWorld ? GetOvercastAmountAt(Now) : 0.0f;
	const double Hour = Clock.AnchorServerSeconds >= 0.0 ? Clock.HourAt(Now) : FRPGSkyClock::WrapHours(InitialHour);
	ApplyLighting(Hour, Overcast, bGameWorld ? Lightning->UpdatePresentation(Now) : 0.0f);
	ApplyWeatherOverrides(Overcast);
	Rain->SetRainAmount(bGameWorld ? GetRainAmountAt(Now) : 0.0f);
	// Snow continues to accumulate or melt after the sky stops ticking.
	Snow->SetComponentTickEnabled(bGameWorld && FApp::CanEverRender() && (Weather.Target == ERPGSkyWeather::Snow ||
		Weather.SnowAt(Now) > 0.0f || Weather.SnowCoverAt(Now) > 0.0f || Snow->HasPresentation()));
	// A client's server-time estimate can move backward. Keep sampling until the server confirms the endpoint.
	SetActorTickEnabled(bGameWorld && (Clock.CycleSeconds > 0.0 || Weather.DurationSeconds > 0.0f || Lightning->HasPendingStrike()));
}

void ARPGDynamicSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshPresentation();
}

void ARPGDynamicSky::ApplyLighting(double Hour, float Overcast, float Flash)
{
	// Light rays point down at noon. Using the same angle through midnight keeps the orbit continuous.
	const double Angle = (Hour - 6.0) * 15.0;
	const FVector SunRay = FRotator(0.0, 0.0, OrbitTiltDegrees).RotateVector(FRotator(-Angle, 0.0, 0.0).Vector());
	Sun->SetRelativeRotation(SunRay.Rotation());
	Moon->SetRelativeRotation((-SunRay).Rotation());

	const float Height = -Sun->GetForwardVector().Z;
	const float SunWeight = FMath::SmoothStep(-0.12f, 0.16f, Height);
	const float MoonWeight = FMath::SmoothStep(-0.08f, 0.16f, -Height);
	const float DirectLightScale = FMath::Lerp(1.0f, OvercastDirectLightScale, Overcast);
	const float Daylight = FMath::SmoothStep(-0.15f, 0.25f, Height);
	const float FlashLux = Flash * FMath::Lerp(2.7f, 9.0f, Daylight);
	Sun->SetIntensity((SunIntensity * DirectLightScale + FlashLux) * SunWeight);
	Moon->SetIntensity((MoonIntensity * DirectLightScale + FlashLux) * MoonWeight);
	Sun->SetForwardShadingPriority(Height >= 0.0f ? 1 : 0);
	Moon->SetForwardShadingPriority(Height < 0.0f ? 1 : 0);

	NightExposure->BlendWeight = 1.0f - Daylight;
	const FLinearColor NightFog(0.008f, 0.013f, 0.03f);
	const FLinearColor DayFog(0.45f, 0.58f, 0.72f);
	HeightFog->SetFogInscatteringColor(FMath::Lerp(NightFog, DayFog, Daylight).Desaturate(0.7f * Overcast));
}

void ARPGDynamicSky::ApplyWeatherOverrides(float Overcast)
{
	// A deferred spawn or initial replication can set weather before the cloud material is registered.
	if (LastAppliedOvercast == Overcast || (Overcast > 0.0f && !Clouds->IsRegistered()))
	{
		return;
	}

	static const FName CoverageParameter(TEXT("Cloud_GlobalCoverage"));
	if (LastAppliedOvercast == 0.0f)
	{
		ClearFogDensity = HeightFog->FogDensity;
		ClearSunShadowAmount = Sun->ShadowAmount;
		ClearMoonShadowAmount = Moon->ShadowAmount;
		UMaterialInterface* Source = Clouds->GetMaterial();
		if (Source && Source->GetScalarParameterValue(CoverageParameter, ClearCloudCoverage))
		{
			ClearCloudMaterial = Source;
			UMaterialInstanceDynamic* SourceInstance = Cast<UMaterialInstanceDynamic>(Source);
			UMaterialInterface* Parent = SourceInstance ? SourceInstance->Parent.Get() : Source;
			WeatherCloudMaterial = UMaterialInstanceDynamic::Create(Parent, this);
			if (SourceInstance)
			{
				WeatherCloudMaterial->CopyParameterOverrides(SourceInstance);
			}
			Clouds->SetMaterial(WeatherCloudMaterial);
		}
	}

	HeightFog->SetFogDensity(ClearFogDensity + Overcast * OvercastFogDensityIncrease);
	const float ShadowScale = FMath::Lerp(1.0f, 0.25f, Overcast);
	Sun->SetShadowAmount(ClearSunShadowAmount * ShadowScale);
	Moon->SetShadowAmount(ClearMoonShadowAmount * ShadowScale);
	if (WeatherCloudMaterial && Clouds->GetMaterial() == WeatherCloudMaterial)
	{
		if (Overcast > 0.0f)
		{
			WeatherCloudMaterial->SetScalarParameterValue(CoverageParameter, ClearCloudCoverage + Overcast * OvercastCoverageIncrease);
		}
		else
		{
			Clouds->SetMaterial(ClearCloudMaterial);
		}
	}
	if (Overcast == 0.0f)
	{
		WeatherCloudMaterial = nullptr;
		ClearCloudMaterial = nullptr;
	}
	LastAppliedOvercast = Overcast;
}
