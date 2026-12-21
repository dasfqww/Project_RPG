#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

namespace RPGGreatSwordPose
{
    // Manny component space, after montage blending and before socket updates.
    void Apply(const FReferenceSkeleton& Skeleton, TArrayView<FTransform> Pose, float Weight);
}