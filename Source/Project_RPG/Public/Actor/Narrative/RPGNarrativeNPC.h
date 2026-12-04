#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/InteractionInterface.h"
#include "RPGNarrativeNPC.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimSequence;
class UTextRenderComponent;
class URPGNarrativeDialogueWidget;
class ULocalPlayer;
class UWidgetComponent;

/** Placeable dialogue entry point. Quest authority remains in the narrative backend. */
UCLASS()
class PROJECT_RPG_API ARPGNarrativeNPC : public AActor, public IInteractionInterface
{
    GENERATED_BODY()
public:
    ARPGNarrativeNPC();
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginFocus() override;
    virtual void EndFocus() override;
    virtual void Interact(APlayerController* PlayerController) override;
    virtual bool CanApproveRidingLocalInteraction(APlayerController* Controller) const override;
    virtual FGuid GetRidingLocalInteractionIdentity() const override;
    UFUNCTION(BlueprintCallable, Category="RPG|Narrative") bool OpenDialogue(APlayerController* PlayerController);
    UFUNCTION(BlueprintPure, Category="RPG|Narrative") bool CanInteractWith(APlayerController* PlayerController) const;
    UFUNCTION(BlueprintPure, Category="RPG|Narrative") URPGNarrativeDialogueWidget* GetOpenDialogue(APlayerController* PlayerController) const;
    bool HasEntry(const FString& DialogueId) const { return DialogueEntryIds.Contains(DialogueId); }
    bool IsShopkeeper() const { return bShopkeeper; }
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC") TObjectPtr<USphereComponent> InteractionBounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC") TObjectPtr<UStaticMeshComponent> Appearance;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC") TObjectPtr<USkeletalMeshComponent> DialogueAppearance;
    UPROPERTY(EditInstanceOnly, Category="RPG|Narrative|Presentation") TObjectPtr<UAnimSequence> IdleAnimation;
    UPROPERTY(EditInstanceOnly, Category="RPG|Narrative|Presentation") TObjectPtr<UAnimSequence> DialogueAnimation;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC") TObjectPtr<UTextRenderComponent> Nameplate;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RPG|Narrative") FText DisplayName;
    UPROPERTY(EditInstanceOnly, Category="RPG|Shop") bool bShopkeeper = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RPG|Narrative") TArray<FString> DialogueEntryIds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RPG|Narrative", meta=(ClampMin="50", ClampMax="1000")) float InteractionDistance = 250.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RPG|Narrative") bool bShowPersonalQuestMarker = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RPG|Narrative", meta=(ClampMin="50", ClampMax="10000")) float QuestMarkerDistance = 2000.f;
private:
    friend struct FRPGNarrativeTestAccess;
    bool HasValidEntries() const;
    bool CanOpenDialogue(APlayerController* Controller) const;
    void RefreshPersonalMarkers();
    void RefreshDialogueMotion();
    TMap<TWeakObjectPtr<ULocalPlayer>, TWeakObjectPtr<UWidgetComponent>> PersonalMarkers;
    TMap<TWeakObjectPtr<ULocalPlayer>, TWeakObjectPtr<URPGNarrativeDialogueWidget>> OpenPanels;
};
