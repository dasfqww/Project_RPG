#include "UI/Lobby/RPGCharacterLineupStage.h"
#include "Character/RPGPlayerLook.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float SlotSpacing = 178.f;
	const FVector LineupCamera(950, 0, 118);
	const FVector TitleCamera(410, 0, 130);
	const FVector CreationCamera(355, 0, 92);
	constexpr float FacingCameraYaw = -78.f;

	float SlotCenter(int32 Index)
	{
		return (2.5f - Index) * SlotSpacing;
	}
}

ARPGCharacterLineupStage::ARPGCharacterLineupStage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.f / 24.f;
	SetReplicates(false);
	SetActorEnableCollision(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("StageRoot"));

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Warrior(
		TEXT("/Game/Characters/Packs/InfinityBladeWarriors/Character/CompleteCharacters/SK_CharM_Ram"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(
		TEXT("/Game/Characters/Animations/Player/GreatSword/Frank_RPG_GreatSword_Equip_Idle"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sword(TEXT("/Game/Items/Weapons/LongSword"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Player(TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Relaxed(
		TEXT("/Game/Blueprints/Character/Player/Manny/Animations/Hero_Unarmed_Idle_Relax_1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Stone(TEXT("/Game/Environment/Packs/Arena/Meshes/SM_Floor4m"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Pillar(TEXT("/Game/Environment/Packs/Arena/Meshes/SM_Pillar05"));

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("LineupCamera"));
	Capture->SetupAttachment(RootComponent);
	Capture->SetRelativeLocation(LineupCamera);
	Capture->SetRelativeRotation(FRotator(0, 180, 0));
	Capture->FOVAngle = 60.f;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->ShowFlags.SetAtmosphere(false);
	auto& Post = Capture->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = 1.f;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_MotionBlurAmount = true;
	Post.MotionBlurAmount = 0.f;
	Post.bOverride_FilmGrainIntensity = true;
	Post.FilmGrainIntensity = 0.f;

	auto AddArchitecture = [this](FName Name, UStaticMesh* Mesh, FVector Anchor,
		FRotator Rotation, FVector Scale, bool bGrounded)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Mesh);
		FTransform Transform(Rotation, Anchor, Scale);
		if (Mesh)
		{
			const FBox Bounds = Mesh->GetBoundingBox();
			FVector Pivot = Bounds.GetCenter();
			if (bGrounded) Pivot.Z = Bounds.Min.Z;
			Transform.AddToTranslation(-Transform.TransformVector(Pivot));
		}
		Part->SetRelativeTransform(Transform);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	};
	AddArchitecture(TEXT("StoneFloor"), Stone.Object, FVector(145, 0, -5),
		FRotator::ZeroRotator, FVector(3.5, 4.6, 1), false);
	AddArchitecture(TEXT("RearWall"), Stone.Object, FVector(-310, 0, 190),
		FRotator(-90, 0, 0), FVector(2.1, 4.6, 1), false);
	for (int32 Index = 0; Index <= SlotCount; ++Index)
	{
		AddArchitecture(FName(*FString::Printf(TEXT("Pillar%d"), Index)), Pillar.Object,
			FVector(-227, SlotCenter(Index) + SlotSpacing * .5f, -5),
			FRotator::ZeroRotator, FVector(.75, .75, 1.3), true);
	}

	auto AddLight = [this](FName Name, FVector Position, FLinearColor Color, float Intensity, float Radius)
	{
		auto* Light = CreateDefaultSubobject<UPointLightComponent>(Name);
		Light->SetupAttachment(RootComponent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(Position);
		Light->SetLightColor(Color);
		Light->bUseInverseSquaredFalloff = false;
		Light->SetIntensity(Intensity);
		Light->SetAttenuationRadius(Radius);
		Light->SetCastShadows(false);
		return Light;
	};
	AddLight(TEXT("CoolFill"), FVector(345, 0, 320), FLinearColor(.68f, .78f, 1.f), 5.1f, 1400.f);
	AddLight(TEXT("LeftFill"), FVector(240, 420, 184), FLinearColor(.65f, .79f, 1.f), 3.1f, 690.f);
	AddLight(TEXT("RightFill"), FVector(240, -420, 184), FLinearColor(.65f, .79f, 1.f), 3.1f, 690.f);
	AddLight(TEXT("WallLight"), FVector(-110, 0, 215), FLinearColor(.5f, .68f, 1.f), 3.5f, 1250.f);
	AddLight(TEXT("FloorFill"), FVector(240, 0, 55), FLinearColor(.8f, .86f, 1.f), 2.5f, 1150.f);

	auto AddCharacter = [this](int32 Index, FVector Position, float Yaw)
	{
		auto* Body = CreateDefaultSubobject<USkeletalMeshComponent>(FName(*FString::Printf(TEXT("Warrior%d"), Index)));
		Body->SetupAttachment(RootComponent);
		Body->SetRelativeLocation(Position);
		Body->SetRelativeRotation(FRotator(0, Yaw, 0));
		const bool bRoster = Index < SlotCount;
		Body->SetSkeletalMesh(bRoster ? Player.Object : Warrior.Object);
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->OverrideAnimationData(bRoster ? Relaxed.Object : Idle.Object, true, true, .29f * Index);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (bRoster) return Body;
		auto* Weapon = CreateDefaultSubobject<UStaticMeshComponent>(FName(*FString::Printf(TEXT("GreatSword%d"), Index)));
		Weapon->SetupAttachment(Body, TEXT("WeaponHandSocket"));
		Weapon->SetStaticMesh(Sword.Object);
		Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Body;
	};
	for (int32 Index = 0; Index < SlotCount; ++Index)
	{
		const float Center = SlotCenter(Index);
		Characters.Add(AddCharacter(Index, FVector(0, Center, 0), -90.f - .025f * Center));
		SlotLights.Add(AddLight(FName(*FString::Printf(TEXT("SlotKey%d"), Index)),
			FVector(115, Center, 170), FLinearColor(1.f, .72f, .42f), 3.5f, 265.f));
	}
	CloseupCharacter = AddCharacter(SlotCount, FVector::ZeroVector, FacingCameraYaw);
}

void ARPGCharacterLineupStage::SetRosterCharacter(int32 Slot, const FString& CharacterId, const FString& ClassId)
{
	if (!Characters.IsValidIndex(Slot) || (RosterIds[Slot] == CharacterId && RosterClasses[Slot] == ClassId)) return;
	RosterIds[Slot] = CharacterId;
	RosterClasses[Slot] = ClassId;
	FGuid Id;
	FGuid::Parse(CharacterId, Id);
	FRPGPlayerLook::Load(Id).ApplyTo(*Characters[Slot], ClassId);
}

void ARPGCharacterLineupStage::BeginPlay()
{
	Super::BeginPlay();
	Image = NewObject<UTextureRenderTarget2D>(this);
	Image->ClearColor = FLinearColor(.012f, .018f, .027f, 1.f);
	Image->RenderTargetFormat = RTF_RGBA8_SRGB;
	Image->InitAutoFormat(ImageWidth, ImageHeight);
	Capture->TextureTarget = Image;
	Capture->ShowOnlyActorComponents(this);
}

void ARPGCharacterLineupStage::Present(uint8 OccupiedSlots, int32 SelectedSlot, ERPGLineupView View, float PortraitYaw)
{
	const bool bCreation = View == ERPGLineupView::Creation;
	const bool bCloseup = bCreation || View == ERPGLineupView::Title;
	TargetYaw = bCreation ? -108.f + PortraitYaw : FacingCameraYaw;
	if (View != ActiveView)
	{
		UpdateFraming(View);
		Capture->SetRelativeLocation(CameraTarget);
		Capture->bCameraCutThisFrame = true;
		CloseupCharacter->SetRelativeRotation(FRotator(0, TargetYaw, 0));
		ActiveView = View;
	}
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		const bool bVisible = !bCloseup && (OccupiedSlots & (1 << Index)) != 0;
		const bool bSelected = bVisible && Index == SelectedSlot;
		Characters[Index]->SetVisibility(bVisible, true);
		Characters[Index]->SetComponentTickEnabled(bVisible);
		Characters[Index]->SetRelativeLocation(FVector(bSelected ? 23.f : 0.f, SlotCenter(Index), 0));
		SlotLights[Index]->SetVisibility(bSelected);
	}
	CloseupCharacter->SetVisibility(bCloseup, true);
	CloseupCharacter->SetComponentTickEnabled(bCloseup);
	if (bCloseup) SlotLights[2]->SetVisibility(true);
}

void ARPGCharacterLineupStage::UpdateFraming(ERPGLineupView View)
{
	const bool bCreation = View == ERPGLineupView::Creation;
	FIntPoint Size = bCreation ? FIntPoint(PortraitWidth, PortraitHeight) : FIntPoint(ImageWidth, ImageHeight);
	CameraTarget = bCreation ? CreationCamera : View == ERPGLineupView::Title ? TitleCamera : LineupCamera;
	Capture->FOVAngle = bCreation ? 35.f : 60.f;
	if (View == ERPGLineupView::FullscreenRoster)
	{
		const auto* Viewport = GetWorld()->GetGameViewport();
		const FIntPoint Pixels = Viewport && Viewport->Viewport ? Viewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
		if (Pixels.X > 0 && Pixels.Y > 0)
		{
			// Cap the capture workload and keep the projection at the viewport aspect ratio.
			const float Scale = FMath::Min(1.f, 1920.f / FMath::Max(Pixels.X, Pixels.Y));
			Size = FIntPoint(FMath::Max(1, FMath::RoundToInt(Pixels.X * Scale)),
				FMath::Max(1, FMath::RoundToInt(Pixels.Y * Scale)));
			const float ViewHeight = 2.f * LineupCamera.X * FMath::Tan(FMath::DegreesToRadians(30.f)) * Size.Y / Size.X;
			CameraTarget.Z = .16f * ViewHeight;
		}
	}
	if (Image && (Image->SizeX != Size.X || Image->SizeY != Size.Y))
	{
		Image->ResizeTarget(Size.X, Size.Y);
		Capture->bCameraCutThisFrame = true;
	}
}

void ARPGCharacterLineupStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ActiveView == ERPGLineupView::FullscreenRoster) UpdateFraming(ActiveView);
	if (ActiveView == ERPGLineupView::Creation)
	{
		const FRotator Facing = FMath::RInterpTo(CloseupCharacter->GetRelativeRotation(),
			FRotator(0, TargetYaw, 0), DeltaSeconds, 12.f);
		CloseupCharacter->SetRelativeRotation(Facing);
	}
	Capture->SetRelativeLocation(FMath::VInterpTo(Capture->GetRelativeLocation(), CameraTarget, DeltaSeconds, 8.f));
	if (Image) Capture->CaptureScene();
}
