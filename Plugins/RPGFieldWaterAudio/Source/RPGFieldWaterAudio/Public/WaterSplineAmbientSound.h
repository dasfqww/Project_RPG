#pragma once

#include "Sound/AmbientSound.h"
#include "WaterSplineAmbientSound.generated.h"

class AWaterBody;

/** Places one looping voice on the stretch of water nearest the local listener. */
UCLASS()
class RPGFIELDWATERAUDIO_API AWaterSplineAmbientSound : public AAmbientSound
{
	GENERATED_BODY()

public:
	explicit AWaterSplineAmbientSound(const FObjectInitializer& ObjectInitializer);
	virtual void Tick(float DeltaSeconds) override;

private:
	/** A river's centerline or a lake's closed shoreline, in the same level as this actor. */
	UPROPERTY(EditInstanceOnly, Category = "Water")
	TObjectPtr<AWaterBody> WaterBody;
};
