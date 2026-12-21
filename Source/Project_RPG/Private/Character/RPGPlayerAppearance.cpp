#include "Character/RPGPlayerAppearance.h"
#include "Character/RPGGreatSwordPose.h"
#include "Character/RPGStaffPose.h"
#include "Component/Equipment/RPGPlayerWeaponLoadoutComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "Item/Equipment/RPGWearableArmor.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/UnrealNetwork.h"
#include "Online/RPGDungeonSessionSubsystem.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGPlayerAppearance)

namespace
{
    constexpr TCHAR FaceSection[] = TEXT("ProjectRPG.PlayerFaces");

    // A release can jump from the looping spin into a differently phased
    // follow-through. Ease the torso and the already solved two-hand grip
    // together for that discontinuity. Keep the planted feet and root motion.
    void EaseSpinRelease(USkeletalMeshComponent& Mesh, float DeltaSeconds)
    {
        const UAnimInstance* Anim = Mesh.GetAnimInstance();
        const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
        if (!Montage || Montage->GetFName() != TEXT("AM_PlayerToggleSkill") ||
            DeltaSeconds <= 0.f || DeltaSeconds > .05f) return;

        const FReferenceSkeleton& Rig = Mesh.GetSkeletalMeshAsset()->GetRefSkeleton();
        const int32 Spine = Rig.FindBoneIndex(TEXT("spine_01"));
        const int32 Chest = Rig.FindBoneIndex(TEXT("spine_05"));
        auto& Pose = Mesh.GetEditableComponentSpaceTransforms();
        const auto& Previous = Mesh.GetComponentSpaceTransforms();
        if (!Pose.IsValidIndex(Spine) || !Pose.IsValidIndex(Chest) || Pose.Num() != Rig.GetNum() ||
            Previous.Num() != Pose.Num() || Previous.GetData() == Pose.GetData()) return;

        const FVector From = Previous[Chest].GetRotation().GetAxisZ().GetSafeNormal2D();
        const FVector To = Pose[Chest].GetRotation().GetAxisZ().GetSafeNormal2D();
        if (From.IsNearlyZero() || To.IsNearlyZero()) return;
        const double Yaw = FMath::Atan2(FVector::CrossProduct(From, To).Z, FVector::DotProduct(From, To));
        // Leave ordinary rotation alone and cap recovery so the blade cannot
        // lag a full swing on a late animation update.
        const double Limit = FMath::Max(FMath::DegreesToRadians(90.), 50. * DeltaSeconds);
        const double Extra = FMath::Clamp(FMath::Abs(Yaw) - Limit, 0., FMath::DegreesToRadians(25.));
        if (Extra <= 0.) return;

        const FVector Pivot = Pose[Spine].GetTranslation();
        const FQuat Lag(FVector::UpVector, -FMath::Sign(Yaw) * Extra);
        for (int32 I = Spine; I < Pose.Num(); ++I)
        {
            if (I != Spine && !Rig.BoneIsChildOf(I, Spine)) continue;
            Pose[I].SetTranslation(Pivot + Lag.RotateVector(Pose[I].GetTranslation() - Pivot));
            Pose[I].SetRotation((Lag * Pose[I].GetRotation()).GetNormalized());
        }
    }
}

URPGPlayerAppearance::URPGPlayerAppearance()
{
    SetIsReplicatedByDefault(true);
    PlayerBody = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
        TEXT("/Game/Characters/PlayerBaseB/SKM_PlayerBaseB.SKM_PlayerBaseB")));
}

void URPGPlayerAppearance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(URPGPlayerAppearance, Face);
    DOREPLIFETIME(URPGPlayerAppearance, Style);
}

USkeletalMeshComponent* URPGPlayerAppearance::Body() const
{
    const auto* Character = Cast<ACharacter>(GetOwner());
    return Character ? Character->GetMesh() : nullptr;
}

void URPGPlayerAppearance::BeginPlay()
{
    Super::BeginPlay();
    // Skill records are owner-only. Publish just the resulting appearance.
    if (GetOwner()->HasAuthority())
    {
        if (auto* Skills = GetOwner()->FindComponentByClass<URPGPlayerSkillComponent>())
        {
            Skills->OnSkillDataChanged.AddDynamic(this, &ThisClass::HandleProgressionChanged);
            HandleProgressionChanged(FGameplayTag());
        }
    }
    if (GetNetMode() == NM_DedicatedServer) return;
    const auto* Mesh = Body();
    if (!Mesh || !Mesh->GetSkeletalMeshAsset() ||
        Mesh->GetSkeletalMeshAsset()->GetPathName() != TEXT("/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny.SKM_PlayerManny"))
        return;

    RestoreLocalFace();
    if (PlayerBody.IsValid()) InstallBody();
    else UAssetManager::GetStreamableManager().RequestAsyncLoad(PlayerBody.ToSoftObjectPath(),
        FStreamableDelegate::CreateUObject(this, &ThisClass::InstallBody));
}

void URPGPlayerAppearance::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Skills = GetOwner()->FindComponentByClass<URPGPlayerSkillComponent>())
        Skills->OnSkillDataChanged.RemoveDynamic(this, &ThisClass::HandleProgressionChanged);
    Super::EndPlay(Reason);
}

void URPGPlayerAppearance::HandleProgressionChanged(FGameplayTag SkillTag)
{
    if (SkillTag.IsValid()) return; // Only whole-record changes affect the class.
    const auto* Skills = GetOwner()->FindComponentByClass<URPGPlayerSkillComponent>();
    const auto* Definition = Skills ? Skills->GetPlayerClassDefinition() : nullptr;
    ERPGPlayerStyle Next = ERPGPlayerStyle::Default;
    if (Definition && Definition->ClassId == TEXT("GreatSwordWarrior")) Next = ERPGPlayerStyle::GreatSwordWarrior;
    if (Definition && Definition->ClassId == TEXT("PilgrimCleric")) Next = ERPGPlayerStyle::PilgrimCleric;
    if (Style == Next) return;
    Style = Next;
    RefreshBuild();
    GetOwner()->ForceNetUpdate();
}

void URPGPlayerAppearance::UpdateWeaponGrip(float DeltaSeconds, bool bArmed)
{
    if (!bArmed || Style == ERPGPlayerStyle::Default)
    {
        GripWeight = 0.f;
        return;
    }

    auto* Mesh = Body();
    auto* Loadout = GetOwner()->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
    const auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
    const auto* Component = IsValid(Weapon) ? Weapon->GetWeaponMesh() : nullptr;
    const UStaticMesh* Model = Component ? Component->GetStaticMesh() : nullptr;
    // Use the same Manny transforms on the authority and the visible body.
    if (!Mesh || !Mesh->GetSkeletalMeshAsset() || Mesh->IsSimulatingPhysics() ||
        (!HasFaceControls() && Mesh->GetSkeletalMeshAsset()->GetFName() != TEXT("SKM_PlayerManny")) ||
        !Model || Component->GetAttachParent() != Mesh)
    {
        GripWeight = 0.f;
        return;
    }

    const bool bHolding = Loadout->GetCarryState() == ERPGWeaponCarryState::Drawn;
    if (UsesPilgrimGrip())
    {
        if (RPGStaffPose::Matches(*Weapon) && Component->GetAttachSocketName() == TEXT("hand_r"))
        {
            // The staff is in hand throughout both carry montages.
            const UAnimInstance* Anim = Mesh->GetAnimInstance();
            const bool bDrawing = Loadout->GetCarryState() == ERPGWeaponCarryState::Drawing;
            float ReachBack = bHolding || bDrawing ? 0.f : 1.f;
            if (const UAnimMontage* Carry = !bHolding && Anim ? Anim->GetCurrentActiveMontage() : nullptr)
            {
                const float Progress = FMath::SmoothStep(0.f, .75f * Carry->GetPlayLength(), Anim->Montage_GetPosition(Carry));
                ReachBack = bDrawing ? 1.f - Progress : Progress;
            }
            const float Tuck = Anim ? Anim->CalcSlotMontageLocalWeight(TEXT("FullBodySlot")) : 0.f;
            RPGStaffPose::Apply(Mesh->GetSkeletalMeshAsset()->GetRefSkeleton(),
                Mesh->GetEditableComponentSpaceTransforms(), ReachBack, Tuck);
        }
        return;
    }
    if (Model->GetFName() != TEXT("LongSword") || Component->GetAttachSocketName() != TEXT("WeaponHandSocket"))
    {
        GripWeight = 0.f;
        return;
    }
    GripWeight = FMath::FInterpConstantTo(GripWeight, bHolding ? 1.f : 0.f, DeltaSeconds, 6.f);
    RPGGreatSwordPose::Apply(Mesh->GetSkeletalMeshAsset()->GetRefSkeleton(),
        Mesh->GetEditableComponentSpaceTransforms(), FMath::SmoothStep(0.f, 1.f, GripWeight));
    if (GripWeight >= 1.f) EaseSpinRelease(*Mesh, DeltaSeconds);
}

void URPGPlayerAppearance::RefreshBuild()
{
    GripWeight = 0.f;
    if (HasFaceControls()) Body()->SetMorphTarget(TEXT("Body_Warrior"), Style == ERPGPlayerStyle::GreatSwordWarrior ? 1.f : 0.f);

    // Equipment and class restoration can arrive in either order. Refit an
    // already drawn staff on class changes, including a rollback to default.
    auto* Loadout = GetOwner()->FindComponentByClass<URPGPlayerWeaponLoadoutComponent>();
    auto* Weapon = Loadout ? Loadout->GetPresentationWeapon() : nullptr;
    auto* Mesh = Body();
    if (Mesh && IsValid(Weapon) && RPGStaffPose::Matches(*Weapon) &&
        Loadout->GetCarryState() != ERPGWeaponCarryState::Stowed && Weapon->GetWeaponMesh()->GetAttachParent() == Mesh)
    {
        Weapon->ApplyCarryAttachment(*Mesh, true);
    }
}

void URPGPlayerAppearance::InstallBody()
{
    auto* Mesh = Body();
    auto* Asset = PlayerBody.Get();
    if (!HasBegunPlay() || !Mesh || !Asset || !Mesh->GetSkeletalMeshAsset() ||
        Mesh->GetSkeletalMeshAsset()->GetFName() != TEXT("SKM_PlayerManny")) return;

    // A second pawn can resolve the same asset while its render data is still being built.
    // Keep Manny and the existing followers together until the complete mesh is ready.
    if (Asset->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad) || Asset->IsCompiling())
    {
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,
            [this, Pending = TStrongObjectPtr<USkeletalMesh>(Asset)]
            {
                if (Pending.IsValid()) InstallBody();
            }));
        return;
    }
    if (Mesh->GetSkeletalMeshAsset()->GetSkeleton() != Asset->GetSkeleton()) return;

    Mesh->SetSkeletalMesh(Asset, false);
    Mesh->EmptyOverrideMaterials();
    RefreshBuild();
    RefreshFace();
    // The previous frame belongs to a different mesh and has no matching morph buffer.
    Mesh->ClearMotionVector();

    // Restored gear may already be following Manny when the local body finishes streaming.
    for (USceneComponent* Attached : Mesh->GetAttachChildren())
    {
        if (!IsValid(Attached)) continue;
        if (auto* Part = Cast<ARPGWearableArmor>(Attached->GetOwner())) Part->RefreshWearer();
    }
}

bool URPGPlayerAppearance::HasFaceControls() const
{
    return PlayerBody.IsValid() && Body() && Body()->GetSkeletalMeshAsset() == PlayerBody.Get();
}

bool URPGPlayerAppearance::ApplyFace(USkeletalMeshComponent& Mesh, uint8 Index)
{
    if (Index >= FaceCount) return false;
    Mesh.SetMorphTarget(TEXT("Preset_A"), Index == 0 ? 1.f : 0.f);
    Mesh.SetMorphTarget(TEXT("Preset_C"), Index == 2 ? 1.f : 0.f);
    Mesh.SetMorphTarget(TEXT("Preset_D"), Index == 3 ? 1.f : 0.f);
    return true;
}

void URPGPlayerAppearance::RefreshFace()
{
    if (HasFaceControls()) ApplyFace(*Body(), Face);
}

FString URPGPlayerAppearance::PreferenceKey() const
{
    auto* Instance = GetOwner()->GetGameInstance();
    auto* Session = Instance ? Instance->GetSubsystem<URPGDungeonSessionSubsystem>() : nullptr;
    FGuid Id;
    if (Session && FGuid::Parse(Session->GetSelectedCharacterId(), Id) && Id.IsValid())
        return Id.ToString(EGuidFormats::Digits);
    return GetNetMode() == NM_Standalone ? FString(TEXT("Local")) : FString();
}

void URPGPlayerAppearance::RestoreLocalFace()
{
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Character->IsLocallyControlled() || !Character->IsPlayerControlled() || !GConfig) return;
    const FString Key = PreferenceKey();
    int32 Saved = 1;
    if (!Key.IsEmpty() && GConfig->GetInt(FaceSection, *Key, Saved, GGameUserSettingsIni) &&
        Saved >= 0 && Saved < FaceCount && Saved != Face)
    {
        ServerSelectFace(static_cast<uint8>(Saved));
    }
}

void URPGPlayerAppearance::SelectFace(uint8 Index)
{
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Character->IsLocallyControlled() || Index >= FaceCount || !HasFaceControls()) return;
    ServerSelectFace(Index);
    const FString Key = PreferenceKey();
    if (GConfig && !Key.IsEmpty())
    {
        GConfig->SetInt(FaceSection, *Key, Index, GGameUserSettingsIni);
        GConfig->Flush(false, GGameUserSettingsIni);
    }
}

void URPGPlayerAppearance::ServerSelectFace_Implementation(uint8 Index)
{
    if (Index >= FaceCount || Face == Index) return;
    Face = Index;
    RefreshFace();
    GetOwner()->ForceNetUpdate();
}
