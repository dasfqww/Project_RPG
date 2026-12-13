#include "Item/PickUp/RPGLootPresentationComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "UObject/ConstructorHelpers.h"

namespace RPGLootPresentation
{
	// Matches the custom primitive data slots in the DrapEffet materials.
	constexpr int32 RarityTintIndex = 0;

	FLinearColor RarityTint(const ERPGLootRarity Rarity)
	{
		switch (Rarity)
		{
		case ERPGLootRarity::Epic: return FLinearColor::FromSRGBColor(FColor(164, 92, 255));
		case ERPGLootRarity::Unique: return FLinearColor::FromSRGBColor(FColor(255, 218, 43));
		case ERPGLootRarity::Legendary: return FLinearColor::FromSRGBColor(FColor(53, 237, 103));
		default: return FLinearColor::Transparent;
		}
	}

	constexpr float SettleDuration = 0.18f;
	constexpr double SoundGrace = 0.25;
	constexpr double LaunchFlashDuration = 0.22;
	const TCHAR* LaunchCue(ERPGLootRarity Rarity)
	{
		switch (Rarity)
		{
		case ERPGLootRarity::Epic: return TEXT("Special_Musical_01_Cue");
		case ERPGLootRarity::Unique: return TEXT("Special_Powerup_10_Cue");
		case ERPGLootRarity::Legendary: return TEXT("Special_Powerup_04_Cue");
		default: return TEXT("Abstract_Pop_03_Cue");
		}
	}

	const TCHAR* LandingCue(ERPGLootRarity Rarity)
	{
		switch (Rarity)
		{
		case ERPGLootRarity::Uncommon: return TEXT("Abstract_Pop_03_Cue");
		case ERPGLootRarity::Rare: return TEXT("Special_Musical_01_Cue");
		case ERPGLootRarity::Epic:
		case ERPGLootRarity::Unique: return TEXT("Special_Powerup_04_Cue");
		case ERPGLootRarity::Legendary: return TEXT("Special_Powerup_10_Cue");
		default: return TEXT("Pop_02_Cue");
		}
	}
}

URPGLootPresentationComponent::URPGLootPresentationComponent()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flare(
		TEXT("/Game/Effects/Packs/DrapEffet/Integration/M_LootLaunchFlash.M_LootLaunchFlash"));
	LaunchFlareMaterial = Flare.Object;
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
	SoundConcurrency = TSoftObjectPtr<USoundConcurrency>(FSoftObjectPath(
		TEXT("/Game/Effects/Packs/DrapEffet/Integration/SC_LootDrops.SC_LootDrops")));
	CollectedSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		TEXT("/Game/Assets/Sounds/Interface_And_Item_Sounds/Cues/Abstract_Pop_01_Cue.Abstract_Pop_01_Cue")));
}

void URPGLootPresentationComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Flight);
}

double URPGLootPresentationComponent::ServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World) return 0;
	const AGameStateBase* State = World->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

FVector URPGLootPresentationComponent::EvaluateArc(const FVector& Start, const FVector& End,
	const float Alpha, const float Height)
{
	const float T = FMath::Clamp(Alpha, 0.f, 1.f);
	return FMath::Lerp(Start, End, T) + FVector::UpVector * (4.f * FMath::Max(0.f, Height) * T * (1.f - T));
}

float URPGLootPresentationComponent::EvaluateSettle(const float SecondsAfterLanding)
{
	const float T = FMath::Clamp(SecondsAfterLanding / RPGLootPresentation::SettleDuration, 0.f, 1.f);
	return 7.f * FMath::Sin(PI * T) * (1.f - T);
}

FName URPGLootPresentationComponent::DefaultEffectName(const ERPGLootRarity InRarity)
{
	switch (InRarity)
	{
	case ERPGLootRarity::Uncommon: return TEXT("NE_drop_effects06");
	case ERPGLootRarity::Rare: return TEXT("NE_drop_effects03");
	case ERPGLootRarity::Epic: return TEXT("NE_drop_effects04");
	case ERPGLootRarity::Unique: return TEXT("NE_drop_effects07");
	case ERPGLootRarity::Legendary: return TEXT("NE_drop_effects01");
	default: return TEXT("NE_drop_effect05");
	}
}

void URPGLootPresentationComponent::InitializeRestingDrop(const FGuid& DropId,
	const TOptional<ERPGLootRarity> DefinitionRarity)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !DropId.IsValid() || Flight.DropId == DropId) return;
	Flight = {};
	Flight.DropId = DropId;
	Flight.Rarity = DefinitionRarity.Get(Rarity);
	GetOwner()->ForceNetUpdate();
	if (HasBegunPlay()) RefreshDrop();
}

bool URPGLootPresentationComponent::BeginDropFlight(const FGuid& DropId, const FVector& Origin, const int32 Seed, const FHitResult* Ground)
{
	if (!bEnabled || !GetOwner() || !GetOwner()->HasAuthority() || !DropId.IsValid() || Origin.ContainsNaN()) return false;
	if (Flight.DropId == DropId && Flight.Duration > 0) return false;
	const ERPGLootRarity DropRarity = Flight.DropId == DropId ? Flight.Rarity : Rarity;
	if (HasBegunPlay()) ResetPresentation();
	Flight = {};
	Flight.DropId = DropId;
	Flight.Rarity = DropRarity;
	Flight.Origin = Origin;
	if (Ground && !Ground->ImpactPoint.ContainsNaN() && !Ground->ImpactNormal.ContainsNaN() && Ground->ImpactNormal.Z >= .65f)
	{
		Flight.GroundPoint = Ground->ImpactPoint;
		Flight.GroundNormal = Ground->ImpactNormal;
	}
	Flight.StartedAt = ServerTime() + FMath::Clamp(Seed, 0, 12) * 0.025;
	Flight.Duration = FMath::Clamp(FlightDuration, 0.2f, 2.f);
	Flight.Height = FMath::Clamp(ArcHeight, 0.f, 300.f);
	Flight.Seed = Seed;
	GetOwner()->ForceNetUpdate();
	if (HasBegunPlay()) RefreshDrop();
	return true;
}

bool URPGLootPresentationComponent::IsInFlight() const
{
	return bEnabled && Flight.DropId.IsValid() && Flight.Duration > 0 &&
		ServerTime() < Flight.StartedAt + Flight.Duration;
}

void URPGLootPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!bEnabled || GetNetMode() == NM_DedicatedServer) return;
	SourceMesh = Cast<UStaticMeshComponent>(GetOwner()->GetRootComponent());
	if (!SourceMesh || !SourceMesh->GetStaticMesh()) return;
	bSourceWasVisible = SourceMesh->IsVisible();
	VisualMesh = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("LootVisualMesh"));
	VisualMesh->SetupAttachment(SourceMesh);
	VisualMesh->SetStaticMesh(SourceMesh->GetStaticMesh());
	for (int32 Index = 0; Index < SourceMesh->GetNumMaterials(); ++Index)
		VisualMesh->SetMaterial(Index, SourceMesh->GetMaterial(Index));
	VisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisualMesh->SetCastShadow(SourceMesh->CastShadow);
	VisualMesh->SetRenderCustomDepth(SourceMesh->bRenderCustomDepth);
	VisualMesh->SetCustomDepthStencilValue(SourceMesh->CustomDepthStencilValue);
	VisualMesh->SetCanEverAffectNavigation(false);
	VisualMesh->RegisterComponent();
	// Keep the real collision/interaction shape and replicated transform stationary.
	SourceMesh->SetVisibility(false, false);
	RefreshDrop();
}

void URPGLootPresentationComponent::LoadPresentationAssets()
{
	const ERPGLootRarity DropRarity = GetDropRarity();
	if (LoadedRarity.IsSet() && LoadedRarity.GetValue() == DropRarity) return;
	if (AssetLoad) { AssetLoad->CancelHandle(); AssetLoad.Reset(); }
	LoadedRarity = DropRarity;
	const FString EffectName = DefaultEffectName(DropRarity).ToString();
	ResolvedEffect = GroundEffect.IsNull() ? TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		FString::Printf(TEXT("/Game/Effects/Packs/DrapEffet/VFX/%s.%s"), *EffectName, *EffectName))) : GroundEffect;
	const FString Cue = RPGLootPresentation::LandingCue(DropRarity);
	ResolvedLandingSound = LandingSound.IsNull() ? TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		FString::Printf(TEXT("/Game/Assets/Sounds/Interface_And_Item_Sounds/Cues/%s.%s"), *Cue, *Cue))) : LandingSound;
	const FString StartCue = RPGLootPresentation::LaunchCue(DropRarity);
	ResolvedLaunchSound = LaunchSound.IsNull() ? TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		FString::Printf(TEXT("/Game/Assets/Sounds/Interface_And_Item_Sounds/Cues/%s.%s"), *StartCue, *StartCue))) : LaunchSound;
	TArray<FSoftObjectPath> Paths = {ResolvedEffect.ToSoftObjectPath(), ResolvedLandingSound.ToSoftObjectPath(),
		ResolvedLaunchSound.ToSoftObjectPath()};
	if (!CollectedSound.IsNull()) Paths.Add(CollectedSound.ToSoftObjectPath());
	if (!SoundConcurrency.IsNull()) Paths.Add(SoundConcurrency.ToSoftObjectPath());
	AssetLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			if (!IsValid(GetOwner()) || !VisualMesh || GetOwner()->IsActorBeingDestroyed()) return;
			if (bLanded && PresentedDropId != CollectedDropId) Land(false);
		}));
}

void URPGLootPresentationComponent::OnRep_Flight()
{
	if (HasBegunPlay()) RefreshDrop();
}

void URPGLootPresentationComponent::ResetPresentation()
{
	ClearFlightGlow();
	if (Beam) { Beam->DestroyComponent(); Beam = nullptr; }
	bLanded = false;
	bLaunchSoundPlayed = false;
	SetComponentTickEnabled(false);
	if (VisualMesh)
	{
		VisualMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		VisualMesh->SetVisibility(bSourceWasVisible);
	}
}

void URPGLootPresentationComponent::RefreshDrop()
{
	if (!VisualMesh || GetNetMode() == NM_DedicatedServer || !bEnabled) return;
	if (Flight.DropId != PresentedDropId)
	{
		ResetPresentation();
		PresentedDropId = Flight.DropId;
	}
	LoadPresentationAssets();
	if (Flight.Duration > 0 && SourceMesh) SourceMesh->SetSimulatePhysics(false);
	if (PresentedDropId.IsValid() && PresentedDropId == CollectedDropId) return;
	UpdatePresentation();
}

void URPGLootPresentationComponent::ResolveLandingPose(FVector& Position, FQuat& Rotation) const
{
	Position = GetOwner()->GetActorLocation();
	Rotation = SourceMesh->GetComponentQuat();
	if (Flight.GroundNormal.IsZero()) return;

	const FQuat Floor = FQuat::FindBetweenNormals(FVector::UpVector, Flight.GroundNormal.GetSafeNormal());
	FQuat LocalRotation = Floor.Inverse() * Rotation;
	const FBox LocalBounds = VisualMesh->GetStaticMesh()->GetBoundingBox();
	const FVector Scale = VisualMesh->GetComponentScale();
	FBox FloorBounds = LocalBounds.TransformBy(FTransform(LocalRotation, FVector::ZeroVector, Scale));
	const FVector Size = FloorBounds.GetSize();
	// Tall pickups such as swords should settle on their side.
	if (Size.Z > 1.5 * FMath::Max(Size.X, Size.Y))
	{
		LocalRotation = FQuat(FVector::RightVector, UE_HALF_PI) * LocalRotation;
		FloorBounds = LocalBounds.TransformBy(FTransform(LocalRotation, FVector::ZeroVector, Scale));
	}
	const FVector Center = FloorBounds.GetCenter();
	Position = Flight.GroundPoint + Floor.RotateVector(FVector(-Center.X, -Center.Y, 0.5 - FloorBounds.Min.Z));
	Rotation = Floor * LocalRotation;
}

void URPGLootPresentationComponent::UpdatePresentation()
{
	if (!VisualMesh || !GetOwner()) return;
	FVector LandingPosition;
	FQuat LandingRotation;
	ResolveLandingPose(LandingPosition, LandingRotation);
	const double Age = ServerTime() - Flight.StartedAt;
	if (Flight.Duration > 0 && Age < Flight.Duration)
	{
		const float Alpha = FMath::Clamp(static_cast<float>(Age / Flight.Duration), 0.f, 1.f);
		const FVector Position = EvaluateArc(Flight.Origin, LandingPosition, Alpha, Flight.Height);
		const float Turn = ((Flight.Seed & 1) ? 1.f : -1.f) * 360.f * (1.f - Alpha);
		const FQuat Spin = FRotator(0.f, Turn, 25.f * FMath::Sin(PI * Alpha)).Quaternion();
		const FQuat Tilt = FQuat::Slerp(SourceMesh->GetComponentQuat(), LandingRotation, Alpha);
		VisualMesh->SetWorldLocationAndRotation(Position, Spin * Tilt);
		if (Age >= 0 && bAvailable)
		{
			UpdateLaunchFlash(Age);
			if (!FlightGlow && ResolvedEffect.IsValid())
				FlightGlow = CreateEffect(VisualMesh, TEXT("LootFlightGlow"), FMath::Clamp(EffectScale, 0.1f, 3.f) * 0.6f);
			if (!bLaunchSoundPlayed && Age <= RPGLootPresentation::SoundGrace && ResolvedLaunchSound.IsValid())
			{
				bLaunchSoundPlayed = true;
				PlayCue(ResolvedLaunchSound.Get(), Flight.Origin, SoundVolume * 0.85f);
			}
		}
		SetComponentTickEnabled(true);
		return;
	}
	if (!bLanded)
		Land(Flight.Duration > 0 && Age <= Flight.Duration + RPGLootPresentation::SoundGrace);
	const float SinceLanding = Flight.Duration > 0 ? static_cast<float>(Age - Flight.Duration) : 1.f;
	VisualMesh->SetWorldLocationAndRotation(LandingPosition + FVector::UpVector * EvaluateSettle(SinceLanding), LandingRotation);
	SetComponentTickEnabled(SinceLanding < RPGLootPresentation::SettleDuration);
}

UNiagaraComponent* URPGLootPresentationComponent::CreateEffect(USceneComponent* Parent, const FName Name, const float Scale)
{
	auto* Effect = NewObject<UNiagaraComponent>(GetOwner(), Name);
	Effect->SetupAttachment(Parent);
	// Keep the glow upright and independent of scaled or spinning item meshes.
	Effect->SetAbsolute(false, true, true);
	Effect->SetWorldRotation(FRotator::ZeroRotator);
	Effect->SetWorldScale3D(FVector(Scale));
	Effect->SetAsset(ResolvedEffect.Get());
	Effect->SetAutoActivate(false);
	const FLinearColor Tint = RPGLootPresentation::RarityTint(GetDropRarity());
	Effect->SetCustomPrimitiveDataVector4(RPGLootPresentation::RarityTintIndex, FVector4(Tint.R, Tint.G, Tint.B, Tint.A));
	Effect->RegisterComponent();
	Effect->SetVisibility(bAvailable);
	Effect->Activate(true);
	return Effect;
}

void URPGLootPresentationComponent::ClearFlightGlow()
{
	if (FlightGlow) { FlightGlow->DestroyComponent(); FlightGlow = nullptr; }
	ClearLaunchFlash();
}

void URPGLootPresentationComponent::ClearLaunchFlash()
{
	if (LaunchFlare) { LaunchFlare->DestroyComponent(); LaunchFlare = nullptr; }
	LaunchFlareInstance = nullptr;
	if (LaunchFlash) { LaunchFlash->DestroyComponent(); LaunchFlash = nullptr; }
}

void URPGLootPresentationComponent::UpdateLaunchFlash(const double Age)
{
	if (Age >= RPGLootPresentation::LaunchFlashDuration)
	{
		ClearLaunchFlash();
		return;
	}
	if (!LaunchFlash)
	{
		LaunchFlash = NewObject<UPointLightComponent>(GetOwner(), TEXT("LootLaunchFlash"));
		LaunchFlash->SetupAttachment(VisualMesh);
		LaunchFlash->SetCastShadows(false);
		LaunchFlash->SetAttenuationRadius(250.f);
		const FLinearColor Tint = RPGLootPresentation::RarityTint(GetDropRarity());
		const FLinearColor FlashColor = Tint.A > 0.f ? Tint : FLinearColor(1.f, 0.64f, 0.32f);
		LaunchFlash->SetLightColor(FlashColor);
		LaunchFlash->RegisterComponent();
		if (LaunchFlareMaterial)
		{
			LaunchFlare = NewObject<UMaterialBillboardComponent>(GetOwner(), TEXT("LootLaunchFlare"));
			LaunchFlare->SetupAttachment(VisualMesh);
			LaunchFlare->SetAbsolute(false, true, true);
			LaunchFlare->SetWorldScale3D(FVector::OneVector);
			LaunchFlareInstance = UMaterialInstanceDynamic::Create(LaunchFlareMaterial, LaunchFlare);
			LaunchFlareInstance->SetVectorParameterValue(TEXT("FlashColor"), FlashColor);
			LaunchFlare->AddElement(LaunchFlareInstance, nullptr, false, 70.f, 70.f, nullptr);
			LaunchFlare->RegisterComponent();
		}
	}
	const float Remaining = 1.f - static_cast<float>(Age / RPGLootPresentation::LaunchFlashDuration);
	LaunchFlash->SetIntensity(2000.f * FMath::Square(Remaining));
	if (LaunchFlareInstance) LaunchFlareInstance->SetScalarParameterValue(TEXT("FlashStrength"), Remaining);
}

void URPGLootPresentationComponent::Land(const bool bPlaySound)
{
	bLanded = true;
	ClearFlightGlow();
	const FVector GroundLocation = Flight.GroundNormal.IsZero() ? GetOwner()->GetActorLocation() : Flight.GroundPoint;
	if (ResolvedEffect.IsValid() && !Beam && GetOwner() && PresentedDropId != CollectedDropId)
	{
		Beam = CreateEffect(GetOwner()->GetRootComponent(), TEXT("LootGroundBeam"), FMath::Clamp(EffectScale, 0.1f, 3.f));
		Beam->SetWorldLocation(GroundLocation);
	}
	if (bPlaySound && bAvailable) PlayCue(ResolvedLandingSound.Get(), GroundLocation, SoundVolume);
}

void URPGLootPresentationComponent::SetPickupAvailable(const bool bInAvailable)
{
	bAvailable = bInAvailable;
	if (FlightGlow) FlightGlow->SetVisibility(bAvailable);
	if (LaunchFlash) LaunchFlash->SetVisibility(bAvailable);
	if (LaunchFlare) LaunchFlare->SetVisibility(bAvailable);
	if (Beam) Beam->SetVisibility(bAvailable && PresentedDropId != CollectedDropId);
}

void URPGLootPresentationComponent::SetFocused(const bool bFocused)
{
	if (VisualMesh) VisualMesh->SetRenderCustomDepth(bFocused);
}

void URPGLootPresentationComponent::PlayCue(USoundBase* Sound, const FVector Location, const float Volume)
{
	if (!Sound || !GetOwner() || GetNetMode() == NM_DedicatedServer) return;
	if (!SpatialAttenuation)
	{
		SpatialAttenuation = NewObject<USoundAttenuation>(this);
		SpatialAttenuation->Attenuation.bAttenuate = true;
		SpatialAttenuation->Attenuation.bSpatialize = true;
		SpatialAttenuation->Attenuation.AttenuationShapeExtents = FVector(120.f);
		SpatialAttenuation->Attenuation.FalloffDistance = 1500.f;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Location,
		FMath::Clamp(Volume, 0.f, 1.f), 1.f, 0.f, SpatialAttenuation, SoundConcurrency.Get());
}

void URPGLootPresentationComponent::NotifyCollected()
{
	if (GetOwner() && GetOwner()->HasAuthority() && Flight.DropId.IsValid()) MulticastCollected(Flight.DropId);
}

void URPGLootPresentationComponent::MulticastCollected_Implementation(const FGuid DropId)
{
	if (!DropId.IsValid() || DropId != Flight.DropId || CollectedDropId == DropId) return;
	CollectedDropId = DropId;
	SetComponentTickEnabled(false);
	ClearFlightGlow();
	if (Beam) { Beam->DestroyComponent(); Beam = nullptr; }
	if (VisualMesh) VisualMesh->SetVisibility(false);
	PlayCue(CollectedSound.Get(), GetOwner()->GetActorLocation(), SoundVolume * 0.7f);
}

void URPGLootPresentationComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!IsValid(GetOwner()) || GetOwner()->IsHidden()) { SetComponentTickEnabled(false); return; }
	UpdatePresentation();
}

void URPGLootPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AssetLoad) { AssetLoad->CancelHandle(); AssetLoad.Reset(); }
	ResetPresentation();
	if (VisualMesh) { VisualMesh->DestroyComponent(); VisualMesh = nullptr; }
	if (SourceMesh) SourceMesh->SetVisibility(bSourceWasVisible, false);
	Super::EndPlay(Reason);
}
