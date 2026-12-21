#include "UI/Inventory/Projection/RPGEquipmentPortrait.h"
#include "Character/RPGPlayerAppearance.h"
#include "RPGEquipmentLook.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Character.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PreviewScene.h"

namespace
{
	constexpr int32 PortraitHeight = 720;

	UMeshComponent* MakeMeshCopy(UMeshComponent& Source)
	{
		if (const auto* Skeletal = Cast<USkeletalMeshComponent>(&Source))
		{
			if (!Skeletal->GetSkeletalMeshAsset()) return nullptr;
			auto* Copy = NewObject<UPoseableMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
			Copy->SetSkinnedAssetAndUpdate(Skeletal->GetSkeletalMeshAsset());
			return Copy;
		}
		if (const auto* Static = Cast<UStaticMeshComponent>(&Source))
		{
			if (!Static->GetStaticMesh()) return nullptr;
			auto* Copy = NewObject<UStaticMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
			Copy->SetStaticMesh(Static->GetStaticMesh());
			return Copy;
		}
		return nullptr;
	}

	bool HasRenderableMesh(const UMeshComponent& Mesh)
	{
		if (const auto* Skeletal = Cast<USkeletalMeshComponent>(&Mesh)) return Skeletal->GetSkeletalMeshAsset() != nullptr;
		if (const auto* Static = Cast<UStaticMeshComponent>(&Mesh)) return Static->GetStaticMesh() != nullptr;
		return false;
	}
}

FRPGEquipmentPortrait::FRPGEquipmentPortrait()
{
	Scene = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues()
		.SetEditor(false).SetTransactional(false).SetCreatePhysicsScene(false)
		.SetForceMipsResident(false).SetLightRotation(FRotator(-32.f, 137.f, 0.f))
		.SetLightBrightness(4.2f));
	Scene->DirectionalLight->SetCastShadows(false);
	Scene->DirectionalLight->SetSpecularScale(.5f);
	const auto AddLight = [this](FRotator Direction, float Intensity, FLinearColor Color)
	{
		auto* Light = NewObject<UDirectionalLightComponent>(GetTransientPackage(), NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(Intensity);
		Light->SetLightColor(Color);
		Light->SetSpecularScale(.3f);
		Light->SetCastShadows(false);
		Scene->AddComponent(Light, FTransform(Direction));
	};
	AddLight(FRotator(-10.f, -125.f, 0.f), .95f, FLinearColor::White);
	AddLight(FRotator(-34.f, -34.f, 0.f), 3.f, FLinearColor(.65f, .82f, 1.f));

	// The unlit backdrop keeps dark hair visible without adding light to the equipment.
	Backdrop = NewObject<UStaticMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Backdrop->SetMobility(EComponentMobility::Movable);
	Backdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Backdrop->SetGenerateOverlapEvents(false);
	Backdrop->SetCastShadow(false);
	Backdrop->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	if (UMaterialInstanceDynamic* Material = Backdrop->CreateDynamicMaterialInstance(0, GEngine->EmissiveMeshMaterial))
	{
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(104, 118, 137)));
	}
	Scene->AddComponent(Backdrop, FTransform::Identity);

	Target.Reset(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
	// Keep the tone curve in linear space until Slate samples it. An 8-bit LDR pass
	// dithers before display conversion, most visibly on the hair and dark cloth.
	Target->RenderTargetFormat = RTF_RGBA16f;
	Target->ClearColor = FLinearColor::Black;
	Target->InitAutoFormat(PortraitHeight * 3 / 5, PortraitHeight);

	Capture = NewObject<USceneCaptureComponent2D>(GetTransientPackage(), NAME_None, RF_Transient);
	Capture->TextureTarget = Target.Get();
	Capture->CaptureSource = SCS_FinalToneCurveHDR;
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetLocalExposure(false);
	Capture->ShowFlags.SetAntiAliasing(true);
	Capture->ShowFlags.SetTemporalAA(false);
	FPostProcessSettings& Post = Capture->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = .15f;
	Post.bOverride_VignetteIntensity = true;
	Post.VignetteIntensity = .60f;
	Post.bOverride_FilmGrainIntensity = true;
	Post.FilmGrainIntensity = 0.f;
	// Give metallic materials neutral reflections. Matching colors make the cubemap uniform.
	const FColor AmbientGray(160, 160, 160);
	Post.AmbientCubemap = FImageUtils::CreateCheckerboardCubeTexture(AmbientGray, AmbientGray, 16);
	Post.bOverride_AmbientCubemapIntensity = true;
	Post.AmbientCubemapIntensity = .64f;
	Scene->AddComponent(Capture, FTransform::Identity);
}

FRPGEquipmentPortrait::~FRPGEquipmentPortrait() = default;

UTextureRenderTarget2D* FRPGEquipmentPortrait::Draw(ACharacter& Character, float AspectRatio, const FRPGEquipmentLook* Look)
{
	auto* Body = Character.GetMesh();
	if (!IsValid(Body) || !Body->IsRegistered() || !Body->GetSkeletalMeshAsset()) return nullptr;

	const auto* Appearance = Character.FindComponentByClass<URPGPlayerAppearance>();
	const bool bPlayerBody = Appearance && Appearance->HasFaceControls();
	const bool bEditing = bPlayerBody && Look && Look->IsEditing(&Character);
	TArray<USceneComponent*> Attachments;
	// The base outfit and hair can be covered by fitted armor. Uncover only
	// the portrait copy, leaving the wearer's real equipment untouched.
	const bool bHideEquipment = bEditing && !Look->bShowEquipment;
	if (!bHideEquipment) Body->GetChildrenComponents(true, Attachments);
	TArray<UMeshComponent*> VisibleMeshes{Body};
	for (USceneComponent* Attachment : Attachments)
	{
		auto* Mesh = Cast<UMeshComponent>(Attachment);
		const AActor* Owner = IsValid(Mesh) ? Mesh->GetOwner() : nullptr;
		if (IsValid(Owner) && Mesh->IsRegistered() && Mesh->IsVisible()
			&& (Owner == &Character || (Owner->GetOwner() == &Character && !Owner->IsHidden()))
			&& HasRenderableMesh(*Mesh))
		{
			VisibleMeshes.Add(Mesh);
		}
	}

	for (auto It = MeshCopies.CreateIterator(); It; ++It)
	{
		if (!VisibleMeshes.Contains(It.Key().Get()))
		{
			Scene->RemoveComponent(It.Value());
			It.RemoveCurrent();
		}
	}

	// Use actor yaw for facing, while keeping the visual scale and socket placement.
	const FTransform ActorFrame(FRotator(0.f, Character.GetActorRotation().Yaw, 0.f), Character.GetActorLocation());
	for (UMeshComponent* Source : VisibleMeshes)
	{
		const FTransform Transform = Source->GetComponentTransform().GetRelativeTransform(ActorFrame);
		UMeshComponent*& Copy = MeshCopies.FindOrAdd(Source);
		if (!Copy)
		{
			Copy = MakeMeshCopy(*Source);
			Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Copy->SetGenerateOverlapEvents(false);
			Copy->SetCastShadow(false);
			Scene->AddComponent(Copy, Transform);
		}

		if (auto* SkeletalCopy = Cast<UPoseableMeshComponent>(Copy))
		{
			auto* Skeletal = CastChecked<USkeletalMeshComponent>(Source);
			if (SkeletalCopy->GetSkinnedAsset() != Skeletal->GetSkeletalMeshAsset())
			{
				SkeletalCopy->SetSkinnedAssetAndUpdate(Skeletal->GetSkeletalMeshAsset());
			}
			// The body copy is updated first. Worn armor has no independent local pose.
			USkinnedMeshComponent* PortraitLeader = Skeletal->LeaderPoseComponent.Get() == Body
				? Cast<USkinnedMeshComponent>(MeshCopies.FindRef(Body)) : nullptr;
			SkeletalCopy->SetLeaderPoseComponent(PortraitLeader);
			if (!PortraitLeader)
			{
				SkeletalCopy->CopyPoseFromSkeletalComponent(Skeletal);
				SkeletalCopy->RefreshBoneTransforms();
			}
			// Poseable followers share bones. Each copy needs its own evaluated
			// morph indices, including fitted armor, and the same visible sections.
			SkeletalCopy->ActiveMorphTargets = Skeletal->ActiveMorphTargets;
			SkeletalCopy->MorphTargetWeights = Skeletal->MorphTargetWeights;
			if (Skeletal == Body)
			{
				if (bEditing) Look->Preview(*SkeletalCopy);
				else if (bPlayerBody)
				{
					if (const auto* Palette = Character.FindComponentByClass<URPGPlayerPalette>())
						Palette->GetColors().ApplyTo(*SkeletalCopy);
				}
				for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
				{
					const bool bShow = bHideEquipment || Body->IsMaterialSectionShown(Slot, 0);
					if (SkeletalCopy->IsMaterialSectionShown(Slot, 0) != bShow)
						SkeletalCopy->ShowMaterialSection(Slot, Slot, bShow, 0);
				}
			}
			SkeletalCopy->MarkRenderDynamicDataDirty();
		}
		else
		{
			auto* StaticCopy = CastChecked<UStaticMeshComponent>(Copy);
			UStaticMesh* Asset = CastChecked<UStaticMeshComponent>(Source)->GetStaticMesh();
			if (StaticCopy->GetStaticMesh() != Asset) StaticCopy->SetStaticMesh(Asset);
		}
		Copy->SetWorldTransform(Transform);
		for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
		{
			if (Copy->GetMaterial(Index) != Source->GetMaterial(Index))
				Copy->SetMaterial(Index, Source->GetMaterial(Index));
		}
	}

	const int32 Height = PortraitHeight;
	const int32 Width = FMath::Clamp(FMath::RoundToInt(Height * AspectRatio), 96, Height);
	if (Target->SizeX != Width) Target->ResizeTarget(Width, Height);

	const FBoxSphereBounds BodyBounds = Body->GetSkeletalMeshAsset()->GetBounds().TransformBy(
		Body->GetComponentTransform().GetRelativeTransform(ActorFrame));
	FVector CameraOffset = FVector(1.f, .31f, .04f).GetSafeNormal();
	Capture->OrthoWidth = 2.24f * FMath::Max(BodyBounds.BoxExtent.Z * Width / Height, BodyBounds.BoxExtent.Y);
	FVector Aim = BodyBounds.Origin;
	if (bPlayerBody && (bEditing ? Look->bFaceView : Appearance->bPreviewFace))
	{
		CameraOffset = FVector(1.f, -.21f, .015f).GetSafeNormal();
		// The head pivot sits behind the center of the skull. Leave room for
		// the swept fringe and nose as the preview turns into profile.
		const float Profile = bEditing ? FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Look->Yaw))) : 0.f;
		Aim = ActorFrame.InverseTransformPosition(Body->GetSocketLocation(TEXT("head")))
			+ FVector(bEditing ? 3.5 : 0., 0., 7.5);
		Capture->OrthoWidth = FMath::Max(29.f + 5.f * Profile, 45.f * Width / Height);
	}
	if (bEditing)
		CameraOffset = FVector(1.f, 0.f, .02f).GetSafeNormal().RotateAngleAxis(Look->Yaw, FVector::UpVector);
	// The 100 cm engine plane covers the taller side of this portrait target.
	const float ViewHeight = Capture->OrthoWidth * Height / Width;
	const FVector Center = Aim - CameraOffset * 250.f;
	Backdrop->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(CameraOffset).ToQuat(),
		Center, FVector(1.02f * ViewHeight / 100.f)));
	Capture->SetWorldLocationAndRotation(Aim + 340.f * CameraOffset, (-CameraOffset).Rotation());
	Capture->CaptureScene();
	return Target.Get();
}
