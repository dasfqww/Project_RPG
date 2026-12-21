#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "RPGPlayerAppearance.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/** The server publishes the class silhouette and the player's selected face. */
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
    void UpdateSwordGrip(float DeltaSeconds, bool bArmed);
    bool bPreviewFace = false;
    static bool ApplyFace(USkeletalMeshComponent& Mesh, uint8 Index);
    static constexpr int32 FaceCount = 4;

private:
    UPROPERTY()
    TSoftObjectPtr<USkeletalMesh> PlayerBody;

    UPROPERTY(ReplicatedUsing=RefreshFace)
    uint8 Face = 1; // A, B (neutral), C, D

    UPROPERTY(ReplicatedUsing=RefreshBuild)
    bool bWarriorBuild = false;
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
