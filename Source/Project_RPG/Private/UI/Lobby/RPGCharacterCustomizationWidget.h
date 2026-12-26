#pragma once

#include "Blueprint/UserWidget.h"
#include "RPGCharacterCustomizationWidget.generated.h"

class ACameraActor;
class ASkeletalMeshActor;
struct FRPGEquipmentLook;

/** Owns only a local preview and an uncommitted draft in the customization level. */
UCLASS(Transient)
class URPGCharacterCustomizationWidget final : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetCharacter(const FGuid& Id, const FString& Account, const FString& Name, const FString& Class);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	bool CanSave() const;
	FReply Finish(bool bSave);
	FText GetHint() const;
	TSharedPtr<FRPGEquipmentLook> Draft;
	FGuid CharacterId;
	FString AccountId;
	FString ClassId;
	FText DisplayName;
	TWeakObjectPtr<ASkeletalMeshActor> Preview;
	TWeakObjectPtr<ACameraActor> Camera;
	float Zoom = 1.f;
	int32 LastColors = INDEX_NONE;
	int32 LastFace = INDEX_NONE;
};
