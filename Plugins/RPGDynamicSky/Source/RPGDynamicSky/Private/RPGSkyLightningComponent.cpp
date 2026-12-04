#include "RPGSkyLightningComponent.h"

#include "Components/PostProcessComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY(LogRPGSkyLightning);

float FRPGSkyLightningStrike::FlashAt(double Now) const
{
	const double Age = Now - ServerSeconds;
	if (ServerSeconds < 0.0 || Age < 0.0 || Age >= FlashDuration)
	{
		return 0.0f;
	}
	const float T = static_cast<float>(Age);
	const float First = FMath::SmoothStep(0.0f, 0.03f, T) * (1.0f - FMath::SmoothStep(0.065f, 0.22f, T));
	const float ReturnStroke = 0.43f * FMath::SmoothStep(0.15f, 0.205f, T) * (1.0f - FMath::SmoothStep(0.22f, 0.52f, T));
	return FMath::Max(First, ReturnStroke);
}

URPGSkyLightningComponent::URPGSkyLightningComponent()
	: ThunderSound(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/SW_Thunder.SW_Thunder")))
	, BoltMaterial(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/M_StormLightning.M_StormLightning")))
{
}

void URPGSkyLightningComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (FApp::CanEverRender())
	{
		if (UMaterialInterface* Material = BoltMaterial.LoadSynchronous())
		{
			// Uncooked Standalone can otherwise draw the engine's fallback post-process on the very first flash.
			Material->EnsureIsComplete();
			BoltInstance = UMaterialInstanceDynamic::Create(Material, this);
			FlashVolume = NewObject<UPostProcessComponent>(GetOwner(), TEXT("LightningFlash"), RF_Transient);
			FlashVolume->bEnabled = false;
			FlashVolume->bUnbound = true;
			FlashVolume->Priority = 1.0f;
			FlashVolume->Settings.AddBlendable(BoltInstance, 1.0f);
			FlashVolume->RegisterComponent();
		}
	}
	if (GetWorld()->AllowAudioPlayback() && GetWorld()->GetAudioDeviceRaw())
	{
		LoadedThunder = ThunderSound.LoadSynchronous();
	}
}

void URPGSkyLightningComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Flash = {};
	PendingThunder.Reset();
	LastReceivedSeconds = -1.0;
	if (FlashVolume)
	{
		FlashVolume->DestroyComponent();
		FlashVolume = nullptr;
		BoltInstance = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void URPGSkyLightningComponent::ReceiveStrikes(const TArray<FRPGSkyLightningStrike>& Strikes, double Now)
{
	for (const FRPGSkyLightningStrike& Strike : Strikes)
	{
		if (Strike.ServerSeconds <= LastReceivedSeconds)
		{
			continue;
		}
		LastReceivedSeconds = Strike.ServerSeconds;
		if (Now < Strike.ServerSeconds + FRPGSkyLightningStrike::FlashDuration && FApp::CanEverRender())
		{
			Flash = Strike;
			PlaceBolt(Strike);
		}
		if (LoadedThunder && ThunderVolume > 0.0f && Now < Strike.ServerSeconds + FRPGSkyLightningStrike::Lifetime)
		{
			PendingThunder.Add(Strike);
		}
		UE_LOG(LogRPGSkyLightning, Verbose, TEXT("Received strike %.3f offset=%s pattern=%u bolt=%d age=%.3f"),
			Strike.ServerSeconds, *Strike.Offset.ToCompactString(), Strike.Pattern, Strike.bShowBolt, Now - Strike.ServerSeconds);
	}
}

void URPGSkyLightningComponent::PlaceBolt(const FRPGSkyLightningStrike& Strike)
{
	if (!BoltInstance)
	{
		return;
	}
	FVector Outward = Strike.Offset.GetSafeNormal2D();
	if (Outward.IsNearlyZero())
	{
		Outward = FVector::ForwardVector;
	}
	const float Height = 36000.0f + Strike.Pattern * 1800.0f;
	const FVector Cloud = GetOwner()->GetActorLocation() + Strike.Offset;
	BoltInstance->SetVectorParameterValue(TEXT("Cloud"), FLinearColor(Cloud.X, Cloud.Y, Cloud.Z));
	BoltInstance->SetVectorParameterValue(TEXT("Basis"), FLinearColor(Outward.X, Outward.Y, Height));
	BoltInstance->SetScalarParameterValue(TEXT("Pattern"), Strike.Pattern);
	BoltInstance->SetScalarParameterValue(TEXT("Channel"), Strike.bShowBolt ? 1.0f : 0.0f);
}

float URPGSkyLightningComponent::UpdatePresentation(double Now)
{
	const float Strength = Flash.FlashAt(Now) * FlashIntensity;
	if (Flash.ServerSeconds >= 0.0)
	{
		if (Now >= Flash.ServerSeconds + FRPGSkyLightningStrike::FlashDuration)
		{
			Flash.ServerSeconds = -1.0;
		}
		if (Strength > 0.0f && BoltInstance)
		{
			BoltInstance->SetScalarParameterValue(TEXT("Pulse"), Strength);
		}
		if (FlashVolume)
		{
			FlashVolume->bEnabled = Strength > 0.0f;
		}
	}
	if (!PendingThunder.IsEmpty())
	{
		UpdateThunder(Now);
	}
	return Strength;
}

void URPGSkyLightningComponent::UpdateThunder(double Now)
{
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	const APlayerController* Player = Game ? Game->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	FVector Listener = FVector::ZeroVector, Front, Right;
	if (Player)
	{
		Player->GetAudioListenerPosition(Listener, Front, Right);
	}
	for (int32 I = PendingThunder.Num() - 1; I >= 0; --I)
	{
		const FRPGSkyLightningStrike& Strike = PendingThunder[I];
		if (Now >= Strike.ServerSeconds + FRPGSkyLightningStrike::Lifetime)
		{
			PendingThunder.RemoveAtSwap(I);
			continue;
		}
		const FVector Source = GetOwner()->GetActorLocation() + Strike.Offset;
		const double Distance = FVector::Distance(Listener, Source);
		const double AfterArrival = Now - Strike.ThunderArrival(Distance);
		if (!Player || Distance > FRPGSkyLightningStrike::HearingRadius || AfterArrival < 0.0)
		{
			continue;
		}
		if (AfterArrival <= FRPGSkyLightningStrike::ArrivalGrace)
		{
			const float Pitch = 0.92f + Strike.Pattern * 0.022f;
			UGameplayStatics::PlaySoundAtLocation(this, LoadedThunder, Source, ThunderVolume, Pitch, static_cast<float>(AfterArrival));
			UE_LOG(LogRPGSkyLightning, Verbose, TEXT("Thunder %.3f distance=%.1fcm age=%.3f arrivalError=%.3f"),
				Strike.ServerSeconds, Distance, Now - Strike.ServerSeconds, AfterArrival);
		}
		PendingThunder.RemoveAtSwap(I);
	}
}
