#include "RPGSkySnowComponent.h"

#include "RPGDynamicSky.h"
#include "Components/DecalComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	constexpr int32 DepthResolution = 1024;
	constexpr float CaptureSpan = 16384.0f;
	constexpr float CaptureHeight = 16384.0f;
	// NS_Snowfall spawns into 32 m cubes. Extra padding warms neighbouring cells before they enter view.
	constexpr float CellSize = 3200.0f;
	constexpr float CellMargin = 2250.0f;

	FIntVector SnowCellAt(const FVector& Position)
	{
		return FIntVector(FMath::FloorToInt(Position.X / CellSize), FMath::FloorToInt(Position.Y / CellSize),
			FMath::FloorToInt(Position.Z / CellSize));
	}
}

URPGSkySnowComponent::URPGSkySnowComponent()
	: CoverMaterial(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/M_SnowCover.M_SnowCover")))
	, FlakeMaterial(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/M_Snowflake.M_Snowflake")))
	, FlakeSystem(FSoftObjectPath(TEXT("/RPGDynamicSky/Weather/NS_Snowfall.NS_Snowfall")))
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
	PrimaryComponentTick.TickInterval = 0.15f;
}

void URPGSkySnowComponent::CreatePresentation()
{
	AActor* Owner = GetOwner();
	CoverInstance = UMaterialInstanceDynamic::Create(CoverMaterial.LoadSynchronous(), this);
	FlakeInstance = UMaterialInstanceDynamic::Create(FlakeMaterial.LoadSynchronous(), this);

	UTextureRenderTarget2D* Depth = NewObject<UTextureRenderTarget2D>(this);
	Depth->Filter = TF_Nearest;
	Depth->AddressX = Depth->AddressY = TA_Clamp;
	Depth->InitCustomFormat(DepthResolution, DepthResolution, PF_R32_FLOAT, true);

	DepthCapture = NewObject<USceneCaptureComponent2D>(Owner);
	DepthCapture->ProjectionType = ECameraProjectionMode::Orthographic;
	DepthCapture->CaptureSource = ESceneCaptureSource::SCS_SceneDepth;
	DepthCapture->TextureTarget = Depth;
	DepthCapture->bCaptureEveryFrame = false;
	DepthCapture->bCaptureOnMovement = false;
	DepthCapture->bAutoCalculateOrthoPlanes = false;
	DepthCapture->bUpdateOrthoPlanes = false;
	DepthCapture->ShowFlags.SetSkeletalMeshes(false);
	DepthCapture->ShowFlags.SetParticles(false);
	DepthCapture->ShowFlags.SetDecals(false);
	DepthCapture->ShowFlags.SetTranslucency(false);
	DepthCapture->ShowFlags.SetDynamicShadows(false);
	DepthCapture->ShowFlags.SetLighting(false);
	DepthCapture->HiddenActors.Add(Owner);
	DepthCapture->SetWorldRotation(FRotator(-90.0, 0.0, 0.0));
	DepthCapture->RegisterComponent();

	CoverDecal = NewObject<UDecalComponent>(Owner);
	CoverDecal->SetWorldRotation(DepthCapture->GetComponentRotation());
	CoverDecal->SetDecalMaterial(CoverInstance);
	CoverDecal->SetFadeScreenSize(0.0f);
	CoverDecal->SetSortOrder(-100);
	CoverDecal->RegisterComponent();

	if (CoverInstance)
	{
		CoverInstance->SetTextureParameterValue(TEXT("SkyDepth"), Depth);
	}
	if (FlakeInstance)
	{
		FlakeInstance->SetTextureParameterValue(TEXT("SkyDepth"), Depth);
	}
}

void URPGSkySnowComponent::UpdateDepthCapture(const FBox& Views)
{
	const FVector Span = Views.GetSize();
	const float Width = FMath::GridSnap(CaptureSpan + static_cast<float>(FMath::Max(Span.X, Span.Y)), 256.0f);
	const double Grid = Width / 16.0;
	const FVector Center = Views.GetCenter();
	const FVector Eye(FMath::GridSnap(Center.X, Grid), FMath::GridSnap(Center.Y, Grid),
		FMath::GridSnap(Views.Max.Z, 512.0) + CaptureHeight);
	const float DepthRange = CaptureHeight * 2.0f + FMath::GridSnap(static_cast<float>(Span.Z), 512.0f);
	const double Now = GetWorld()->GetTimeSeconds();
	// Periodically refresh stationary views as sublevels stream in and geometry moves.
	if (LastCaptureTime >= 0.0 && Now - LastCaptureTime < 2.0 && DepthCapture->GetComponentLocation() == Eye &&
		DepthCapture->OrthoWidth == Width && DepthCapture->MaxViewDistanceOverride == DepthRange)
	{
		return;
	}
	LastCaptureTime = Now;
	DepthCapture->OrthoWidth = Width;
	DepthCapture->MaxViewDistanceOverride = DepthRange;
	DepthCapture->SetWorldLocation(Eye);
	DepthCapture->CaptureScene();

	CoverDecal->DecalSize = FVector(DepthRange * 0.5f, Width * 0.5f, Width * 0.5f);
	CoverDecal->SetWorldLocation(Eye - FVector(0.0, 0.0, DepthRange * 0.5));
	CoverDecal->UpdateBounds();
	CoverDecal->MarkRenderTransformDirty();

	const FLinearColor Projection(Eye.X, Eye.Y, Eye.Z, 1.0f / Width);
	if (CoverInstance)
	{
		CoverInstance->SetVectorParameterValue(TEXT("SnowProjection"), Projection);
	}
	if (FlakeInstance)
	{
		FlakeInstance->SetVectorParameterValue(TEXT("SnowProjection"), Projection);
	}
}

void URPGSkySnowComponent::UpdateFlakeCells(const TArray<FVector>& Views, float SnowAmount)
{
	static const FNiagaraVariableBase SpawnRateParameter(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SnowSpawnRate"));
	UNiagaraSystem* System = SnowAmount > 0.0f && FlakeInstance ? FlakeSystem.LoadSynchronous() : nullptr;
	const bool bRateChanged = LastSnowAmount != SnowAmount;
	LastSnowAmount = SnowAmount;
	float SpawnRate = 0.0f;
	TSet<FIntVector> Needed;
	if (System)
	{
		SpawnRate = System->GetExposedParameters().GetParameterValue<float>(SpawnRateParameter) * SnowAmount;
		if (bRateChanged)
		{
			// Individual flakes stay visible in light snow. Fade the last few as cells shut down.
			FlakeInstance->SetScalarParameterValue(TEXT("SnowAmount"), FMath::Min(1.0f, SnowAmount / 0.05f));
		}
		for (const FVector& View : Views)
		{
			const FIntVector Min = SnowCellAt(View - FVector(CellMargin));
			const FIntVector Max = SnowCellAt(View + FVector(CellMargin));
			for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
			{
				for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
				{
					for (int32 X = Min.X; X <= Max.X; ++X)
					{
						Needed.Add(FIntVector(X, Y, Z));
					}
				}
			}
		}
	}

	for (auto It = FlakeCells.CreateIterator(); It; ++It)
	{
		if (!Needed.Remove(It.Key()))
		{
			It.Value()->DestroyComponent();
			It.RemoveCurrent();
		}
		else if (bRateChanged)
		{
			It.Value()->SetVariableFloat(SpawnRateParameter.GetName(), SpawnRate);
		}
	}

	for (const FIntVector& Cell : Needed)
	{
		UNiagaraComponent* Flakes = NewObject<UNiagaraComponent>(GetOwner());
		Flakes->SetAutoActivate(false);
		Flakes->SetAsset(System);
		Flakes->SetRandomSeedOffset(static_cast<int32>(GetTypeHash(Cell)));
		Flakes->SetVariableMaterial(TEXT("User.SnowMaterial"), FlakeInstance);
		Flakes->SetVariableFloat(SpawnRateParameter.GetName(), SpawnRate);
		Flakes->SetWorldLocation((FVector(Cell) + FVector(0.5)) * CellSize + FVector(0.0, 0.0, 230.0));
		Flakes->RegisterComponent();
		Flakes->Activate();
		FlakeCells.Add(Cell, Flakes);
	}
}

void URPGSkySnowComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARPGDynamicSky* Sky = CastChecked<ARPGDynamicSky>(GetOwner());
	const float Falling = Sky->GetSnowAmount();
	const float Cover = Sky->GetSnowCover();
	if (Falling <= 0.0f && Cover <= 0.0f)
	{
		ReleasePresentation();
		SetComponentTickEnabled(false);
		return;
	}

	TArray<FVector> Views;
	FBox ViewBounds(ForceInit);
	if (const UGameInstance* Game = GetWorld()->GetGameInstance())
	{
		for (const ULocalPlayer* Player : Game->GetLocalPlayers())
		{
			if (const APlayerController* Controller = Player->GetPlayerController(GetWorld()))
			{
				FVector Eye;
				FRotator Rotation;
				Controller->GetPlayerViewPoint(Eye, Rotation);
				Views.Add(Eye);
				ViewBounds += Eye;
			}
		}
	}
	if (Views.IsEmpty())
	{
		ReleasePresentation();
		return;
	}
	if (!HasPresentation())
	{
		CreatePresentation();
	}
	UpdateDepthCapture(ViewBounds);
	if (CoverInstance)
	{
		CoverInstance->SetScalarParameterValue(TEXT("SnowCover"), Cover);
	}
	CoverDecal->SetVisibility(Cover > 0.0f && CoverInstance != nullptr);
	UpdateFlakeCells(Views, Falling);
}

void URPGSkySnowComponent::ReleasePresentation()
{
	for (const auto& Pair : FlakeCells)
	{
		Pair.Value->DestroyComponent();
	}
	FlakeCells.Reset();
	if (CoverDecal)
	{
		CoverDecal->DestroyComponent();
		CoverDecal = nullptr;
	}
	if (DepthCapture)
	{
		DepthCapture->DestroyComponent();
		DepthCapture = nullptr;
	}
	CoverInstance = nullptr;
	FlakeInstance = nullptr;
	LastCaptureTime = -1.0;
	LastSnowAmount = -1.0f;
}

void URPGSkySnowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleasePresentation();
	Super::EndPlay(EndPlayReason);
}
