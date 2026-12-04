#pragma once

#include "Components/ActorComponent.h"
#include "RPGSkySnowComponent.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneCaptureComponent2D;

/** Projects a lit snow layer onto sky-visible surfaces and places flakes around local views. */
UCLASS(ClassGroup=(Environment), meta=(DisplayName="Sky Snow"))
class RPGDYNAMICSKY_API URPGSkySnowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URPGSkySnowComponent();
	bool HasPresentation() const { return DepthCapture != nullptr; }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> CoverMaterial;

	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> FlakeMaterial;

	UPROPERTY()
	TSoftObjectPtr<UNiagaraSystem> FlakeSystem;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> DepthCapture;

	UPROPERTY(Transient)
	TObjectPtr<UDecalComponent> CoverDecal;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoverInstance;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlakeInstance;

	UPROPERTY(Transient)
	TMap<FIntVector, TObjectPtr<UNiagaraComponent>> FlakeCells;

	double LastCaptureTime = -1.0;
	float LastSnowAmount = -1.0f;

	void CreatePresentation();
	void ReleasePresentation();
	void UpdateDepthCapture(const FBox& Views);
	void UpdateFlakeCells(const TArray<FVector>& Views, float SnowAmount);
};
