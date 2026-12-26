#include "UI/Lobby/RPGCharacterCustomizationWidget.h"

#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Brushes/SlateColorBrush.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Manager/HttpWebManager.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "Online/RPGOnlineLobbySubsystem.h"
#include "UI/Inventory/Projection/RPGEquipmentLook.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RPGCharacterCustomization"

namespace
{
	constexpr float PanelFraction = .32f;
	constexpr FLinearColor Gold(.89f, .70f, .43f);
	constexpr FLinearColor Ink(.016f, .019f, .024f);
}

void URPGCharacterCustomizationWidget::SetCharacter(const FGuid& Id, const FString& Account,
	const FString& Name, const FString& Class)
{
	SetIsFocusable(true);
	CharacterId = Id;
	AccountId = Account;
	ClassId = Class;
	DisplayName = Id.IsValid() ? FText::FromString(Name) : LOCTEXT("Guest", "미리보기");
	Draft = MakeShared<FRPGEquipmentLook>();
	static_cast<FRPGPlayerLook&>(*Draft) = FRPGPlayerLook::Load(Id);
}

TSharedRef<SWidget> URPGCharacterCustomizationWidget::RebuildWidget()
{
	if (!Draft) return SNullWidget::NullWidget;
	const auto Look = Draft.ToSharedRef();
	auto Button = [](FText Text, FOnClicked Click, bool bPrimary = false)
	{
		static const FButtonStyle Primary = FButtonStyle()
			.SetNormal(FSlateColorBrush(Gold))
			.SetHovered(FSlateColorBrush(FLinearColor(1.f, .85f, .59f)))
			.SetPressed(FSlateColorBrush(FLinearColor(.67f, .49f, .26f)));
		return SNew(SButton).OnClicked(Click).ContentPadding(FMargin(6, 12))
			.ButtonStyle(bPrimary ? &Primary : &FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.ButtonColorAndOpacity(bPrimary ? FLinearColor::White : FLinearColor(.26f, .32f, .4f))
			[
				SNew(STextBlock).Text(Text).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				.ColorAndOpacity(bPrimary ? Ink : FLinearColor::White)
			];
	};
	auto Save = Button(LOCTEXT("Save", "저장 후 돌아가기"), FOnClicked::CreateUObject(this, &ThisClass::Finish, true), true);
	Save->SetEnabled(MakeAttributeUObject(this, &ThisClass::CanSave));
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f - PanelFraction)[ SNew(SSpacer) ]
		+ SHorizontalBox::Slot().FillWidth(PanelFraction)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Ink).Padding(FMargin(30, 32))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[ SNew(STextBlock).Text(LOCTEXT("Title", "커스터마이징")).ColorAndOpacity(Gold)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 22)
				[ SNew(STextBlock).Text(DisplayName).Font(FCoreStyle::GetDefaultFontStyle("Regular", 15)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 24)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().Padding(2, 0)[ Button(LOCTEXT("Face", "얼굴"), FOnClicked::CreateLambda(
						[Look] { Look->bFaceView = true; return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().Padding(2, 0)[ Button(LOCTEXT("Full", "전신"), FOnClicked::CreateLambda(
						[Look] { Look->bFaceView = false; return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().Padding(2, 0)[ Button(LOCTEXT("Front", "정면"), FOnClicked::CreateLambda(
						[Look] { Look->Yaw = 0.f; return FReply::Handled(); })) ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[ SNew(SDPIScaler).DPIScale(1.25f)[ FRPGEquipmentLook::MakeControls(Look, 180.f) ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 16)
				[ SNew(STextBlock).Text_UObject(this, &ThisClass::GetHint).AutoWrapText(true).ColorAndOpacity(Gold) ]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().Padding(2, 0)[ Button(LOCTEXT("Default", "기본값"), FOnClicked::CreateLambda(
						[Look] { *Look = FRPGEquipmentLook(); return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().Padding(2, 0)[ Button(LOCTEXT("Back", "취소"),
						FOnClicked::CreateUObject(this, &ThisClass::Finish, false)) ]
					+ SHorizontalBox::Slot().FillWidth(1.6f).Padding(2, 0)[ Save ]
				]
			]
		];
}

void URPGCharacterCustomizationWidget::NativeConstruct()
{
	Super::NativeConstruct();
	auto* PC = GetOwningPlayer();
	if (!PC || !PC->IsLocalController() || GetWorld()->GetNetMode() != NM_Standalone) return;
	auto* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB.SKM_PlayerBaseB"));
	auto* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Blueprints/Character/Player/Manny/Animations/Hero_Unarmed_Idle_Relax_1.Hero_Unarmed_Idle_Relax_1"));
	if (!Body || !Idle) return;
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags = RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = GetWorld()->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator(0, -90, 0), Spawn);
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(145, -16, 164), FRotator(0, 180, 0), Spawn);
	if (!Preview.IsValid() || !Camera.IsValid()) return;
	Preview->SetActorEnableCollision(false);
	auto* Mesh = Preview->GetSkeletalMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetSkeletalMesh(Body);
	Mesh->PlayAnimation(Idle, true);
	// Hold the relaxed pose still for side-by-side face comparisons.
	Mesh->SetPlayRate(0.f);
	LastFace = LastColors = INDEX_NONE;
	auto* Lens = Camera->GetCameraComponent();
	Lens->SetConstraintAspectRatio(false);
	Lens->bOverrideAspectRatioAxisConstraint = true;
	Lens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
	auto& Post = Lens->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = .85f;
	const FColor AmbientGray(160, 160, 160);
	Post.AmbientCubemap = FImageUtils::CreateCheckerboardCubeTexture(AmbientGray, AmbientGray, 16);
	Post.bOverride_AmbientCubemapIntensity = true;
	Post.AmbientCubemapIntensity = .52f;
	Post.bOverride_MotionBlurAmount = true;
	Post.MotionBlurAmount = 0.f;
	PC->SetViewTarget(Camera.Get());
}

void URPGCharacterCustomizationWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!Preview.IsValid() || !Camera.IsValid() || !Draft) return;
	auto* Mesh = Preview->GetSkeletalMeshComponent();
	if (LastFace != Draft->Face || LastColors != Draft->Colors.Pack())
	{
		Draft->ApplyTo(*Mesh, ClassId);
		LastFace = Draft->Face;
		LastColors = Draft->Colors.Pack();
	}
	if (Mesh->GetPlayRate() != (Draft->bFaceView ? 0.f : .65f))
	{
		if (Draft->bFaceView) Mesh->SetPosition(0.f, false);
		Mesh->SetPlayRate(Draft->bFaceView ? 0.f : .65f);
	}
	Preview->SetActorRotation(FRotator(0, -90.f + Draft->Yaw, 0));
	const FVector2D Size = Geometry.GetLocalSize();
	if (Size.X < 1 || Size.Y < 1) return;
	// Fit the vertical span at the model plane, keeping the model centered in the free part of the viewport.
	Zoom = FMath::FInterpTo(Zoom, Draft->bFaceView ? 1.f : 0.f, DeltaTime, 11.f);
	const FVector Head = Mesh->GetSocketLocation(TEXT("head")) + FVector(0, 0, 5);
	const FVector Aim = FMath::Lerp(FVector(0, 0, 93), Head, Zoom);
	const float Distance = FMath::Lerp(415.f, 142.f, Zoom);
	const float Width = FMath::Lerp(218.f, 53.f, Zoom) * Size.X / Size.Y;
	Camera->SetActorLocation(Aim + FVector(Distance, -.5f * Width * PanelFraction, 0));
	Camera->GetCameraComponent()->SetFieldOfView(2.f * FMath::RadiansToDegrees(FMath::Atan(.5f * Width / Distance)));
}

void URPGCharacterCustomizationWidget::NativeDestruct()
{
	if (Preview.IsValid()) Preview->Destroy();
	if (Camera.IsValid()) Camera->Destroy();
	Super::NativeDestruct();
}

bool URPGCharacterCustomizationWidget::CanSave() const
{
	auto* Game = GetGameInstance();
	if (!Game || !CharacterId.IsValid() || !Preview.IsValid() || !Camera.IsValid()) return false;
	const auto* Lobby = Game->GetSubsystem<URPGOnlineLobbySubsystem>();
	const auto* Web = Game->GetSubsystem<UHttpWebManager>();
	const auto* Flow = Game->GetSubsystem<URPGDungeonSessionSubsystem>();
	FGuid Selected;
	return Lobby && Lobby->IsCharacterCustomizationController(GetOwningPlayer()) && !Lobby->IsFrontendTravelPending()
		&& Web && Web->HasAccessToken() && Web->GetAuthenticatedSteamId() == AccountId
		&& Flow && FGuid::Parse(Flow->GetSelectedCharacterId(), Selected) && Selected == CharacterId;
}

FText URPGCharacterCustomizationWidget::GetHint() const
{
	const auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	if (Lobby && Lobby->IsFrontendTravelPending()) return LOCTEXT("Leaving", "캐릭터 선택으로 돌아가는 중입니다.");
	if (Lobby && Lobby->HasFrontendTravelFailed()) return LOCTEXT("Failed", "캐릭터 선택을 열 수 없습니다. 다시 시도하세요.");
	if (!Preview.IsValid() || !Camera.IsValid()) return LOCTEXT("Missing", "미리보기를 불러오지 못했습니다. 취소를 눌러 돌아가세요.");
	return CanSave() ? LOCTEXT("Local", "외형은 이 PC에 캐릭터별로 저장됩니다.")
		: LOCTEXT("PreviewOnly", "저장하려면 캐릭터 선택에서 로그인 후 내 캐릭터를 선택하세요.");
}

FReply URPGCharacterCustomizationWidget::Finish(bool bSave)
{
	auto* Lobby = GetGameInstance() ? GetGameInstance()->GetSubsystem<URPGOnlineLobbySubsystem>() : nullptr;
	if (!Lobby || Lobby->IsFrontendTravelPending()) return FReply::Handled();
	if (bSave && (!CanSave() || !Draft->Save(CharacterId))) return FReply::Handled();
	Lobby->OpenCharacterSelection(GetOwningPlayer());
	return FReply::Handled();
}

FReply URPGCharacterCustomizationWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_FaceButton_Right) return Finish(false);
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
