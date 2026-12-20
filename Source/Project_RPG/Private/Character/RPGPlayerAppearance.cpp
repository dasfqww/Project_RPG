#include "Character/RPGPlayerAppearance.h"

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

#include UE_INLINE_GENERATED_CPP_BY_NAME(RPGPlayerAppearance)

namespace
{
    constexpr TCHAR FaceSection[] = TEXT("ProjectRPG.PlayerFaces");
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
    DOREPLIFETIME(URPGPlayerAppearance, bWarriorBuild);
}

USkeletalMeshComponent* URPGPlayerAppearance::Body() const
{
    const auto* Character = Cast<ACharacter>(GetOwner());
    return Character ? Character->GetMesh() : nullptr;
}

void URPGPlayerAppearance::BeginPlay()
{
    Super::BeginPlay();
    // Skill records are owner-only. Peers only need the resulting body shape.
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
    const bool bWarrior = Definition && Definition->ClassId == TEXT("GreatSwordWarrior");
    if (bWarriorBuild == bWarrior) return;
    bWarriorBuild = bWarrior;
    RefreshBuild();
    GetOwner()->ForceNetUpdate();
}

void URPGPlayerAppearance::RefreshBuild()
{
    if (HasFaceControls()) Body()->SetMorphTarget(TEXT("Body_Warrior"), bWarriorBuild ? 1.f : 0.f);
}

void URPGPlayerAppearance::InstallBody()
{
    auto* Mesh = Body();
    auto* Asset = PlayerBody.Get();
    if (!HasBegunPlay() || !Mesh || !Asset || !Mesh->GetSkeletalMeshAsset() ||
        Mesh->GetSkeletalMeshAsset()->GetFName() != TEXT("SKM_PlayerManny") ||
        Mesh->GetSkeletalMeshAsset()->GetSkeleton() != Asset->GetSkeleton()) return;

    Mesh->SetSkeletalMesh(Asset, false);
    Mesh->EmptyOverrideMaterials();
    RefreshBuild();
    RefreshFace();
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
