#pragma once

#include "CoreMinimal.h"

class ARPGPlayerWeapon;
struct FReferenceSkeleton;

namespace RPGStaffPose
{
    bool Matches(const ARPGPlayerWeapon& Weapon);
    FTransform HandOffset();
    void Apply(const FReferenceSkeleton& Skeleton, TArrayView<FTransform> Pose, float ReachBack, float Tuck);
}
