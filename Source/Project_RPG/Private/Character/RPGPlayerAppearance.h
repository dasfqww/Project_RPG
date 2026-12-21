#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "RPGPlayerAppearance.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

UENUM()
enum class ERPGPlayerStyle : uint8
{
    Default,
    GreatSwordWarrior,
    PilgrimCleric
};

/** Peers need the silhouette and grip, even when they don't own the class record. */
UCLASS()
class URPGPlayerAppearance final : public UActorComponent
{
    GENERATED_BODY()

public:
    URPGPlayerAppearance();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutProps) const override;
    void RestoreLocalFace();
    void SelectFace(uint8 Index);
    uint8 GetFace() const { return Face; }
    bool HasFaceControls() const;
    bool UsesPilgrimGrip() const { return Style == ERPGPlayerStyle::PilgrimCleric; }
    void UpdateWeaponGrip(float DeltaSeconds, bool bArmed);
    bool bPreviewFace = false;
    static bool ApplyFace(USkeletalMeshComponent& Mesh, uint8 Index);
    static constexpr int32 FaceCount = 4;

private:
    UPROPERTY()
    TSoftObjectPtr<USkeletalMesh> PlayerBody;

    UPROPERTY(ReplicatedUsing=RefreshFace)
    uint8 Face = 1; // A, B (neutral), C, D

    UPROPERTY(ReplicatedUsing=RefreshBuild)
    ERPGPlayerStyle Style = ERPGPlayerStyle::Default;
    float GripWeight = 0.f;

    UFUNCTION()
    void HandleProgressionChanged(FGameplayTag SkillTag);

    UFUNCTION()
    void RefreshBuild();

    UFUNCTION()
    void RefreshFace();

    UFUNCTION(Server, Reliable)
    void ServerSelectFace(uint8 Index);

    void InstallBody();
    FString PreferenceKey() const;
    USkeletalMeshComponent* Body() const;
};
