#include "Character/RPGStaffPose.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Item/Weapon/RPGPlayerWeapon.h"
#include "ReferenceSkeleton.h"
#include "TwoBoneIK.h"

namespace RPGStaffPose
{
namespace
{
    // Centimetres in Manny's right hand. The grip is below the upper pair
    // of brass rings, along the uninterrupted section of the shaft.
    const FVector Palm(-5.647131, 3.997515, -0.447112);
    const FVector Axis = FVector(-0.226138, 0.008331, 0.974060).GetSafeNormal();
    constexpr double BelowPivot = 26.;

    // Parent-space rotations fitted to the round shaft on PlayerBaseB.
    struct FFinger
    {
        FName Bone;
        FQuat Rotation;
    };

    const FFinger Fingers[] = {
        { TEXT("index_metacarpal_r"), FQuat(0.030262, -0.000394, -0.120495, 0.992253) },
        { TEXT("index_01_r"), FQuat(0.079572, -0.136638, -0.516889, 0.841323) },
        { TEXT("index_02_r"), FQuat(-0.039126, -0.011929, -0.524452, 0.850457) },
        { TEXT("index_03_r"), FQuat(0.011371, 0.004641, -0.419209, 0.907807) },
        { TEXT("middle_metacarpal_r"), FQuat(0.061118, -0.057320, -0.079096, 0.993339) },
        { TEXT("middle_01_r"), FQuat(0.058194, -0.152675, -0.649706, 0.742419) },
        { TEXT("middle_02_r"), FQuat(-0.104627, -0.046753, -0.410853, 0.904471) },
        { TEXT("middle_03_r"), FQuat(0.006319, 0.062612, -0.464477, 0.883346) },
        { TEXT("ring_metacarpal_r"), FQuat(0.100086, -0.161455, -0.077872, 0.978699) },
        { TEXT("ring_01_r"), FQuat(-0.045885, -0.113921, -0.638532, 0.759733) },
        { TEXT("ring_02_r"), FQuat(-0.040615, -0.007587, -0.473030, 0.880077) },
        { TEXT("ring_03_r"), FQuat(-0.007429, -0.008639, -0.278094, 0.960486) },
        { TEXT("pinky_metacarpal_r"), FQuat(-0.045404, -0.221478, -0.027006, 0.973733) },
        { TEXT("pinky_01_r"), FQuat(0.028627, -0.053013, -0.698870, 0.712707) },
        { TEXT("pinky_02_r"), FQuat(-0.051576, -0.007826, -0.128207, 0.990374) },
        { TEXT("pinky_03_r"), FQuat(-0.003542, -0.029957, -0.346925, 0.937408) },
        { TEXT("thumb_01_r"), FQuat(-0.165781, 0.210667, -0.545614, 0.794003) },
        { TEXT("thumb_02_r"), FQuat(0.001218, -0.329439, -0.102826, 0.938560) },
        { TEXT("thumb_03_r"), FQuat(0.003430, -0.082222, 0.015470, 0.996488) },
    };
}

bool Matches(const ARPGPlayerWeapon& Weapon)
{
    if (Weapon.GetWeaponType() != ERPGGladiatorWeaponType::Staff ||
        Weapon.DrawnPresentationSocket != TEXT("hand_r")) return false;
    const auto* Mesh = Weapon.GetWeaponMesh();
    const UStaticMesh* Model = IsValid(Mesh) ? Mesh->GetStaticMesh() : nullptr;
    return Model && Model->GetFName() == TEXT("SM_TrainingStaff");
}

FTransform HandOffset()
{
    return FTransform(FRotationMatrix::MakeFromZX(Axis, FVector::YAxisVector).ToQuat(), Palm + Axis * BelowPivot);
}

void Apply(const FReferenceSkeleton& Skeleton, TArrayView<FTransform> Pose, float ReachBack, float Tuck)
{
    if (Pose.Num() != Skeleton.GetNum()) return;
    bool bComplete = true;
    const auto Bone = [&](FName Name)
    {
        const int32 Index = Skeleton.FindBoneIndex(Name);
        bComplete &= Pose.IsValidIndex(Index);
        return Index;
    };
    const int32 Shoulder = Bone(TEXT("upperarm_r")), Elbow = Bone(TEXT("lowerarm_r")), Wrist = Bone(TEXT("hand_r"));
    const int32 Upper[] = {Bone(TEXT("upperarm_twist_01_r")), Bone(TEXT("upperarm_twist_02_r"))};
    const int32 Lower[] = {Bone(TEXT("lowerarm_twist_01_r")), Bone(TEXT("lowerarm_twist_02_r"))};
    int32 Joints[UE_ARRAY_COUNT(Fingers)];
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Fingers)); ++I) Joints[I] = Bone(Fingers[I].Bone);
    if (!bComplete) return;

    // Manny faces +Y. Follow the shoulder and retain a little of the stride.
    const FTransform OldUpper = Pose[Shoulder];
    const FVector Start = OldUpper.GetLocation();
    const FVector Sway = (Pose[Wrist].GetLocation() - Start - FVector(-21., 7., 16.)) * .15;
    const double Crouch = FMath::SmoothStep(0., 34., 135. - Start.Z);
    FVector Target = Start + FVector(-23., 26. + 17. * Crouch, -25.) + Sway.GetClampedToMaxSize(2.);
    Target.X = FMath::Min(Target.X, -43.);
    Target.Z = FMath::Max(Target.Z, 110.);
    FVector Bend(-.3 - .7 * Crouch, -.04 - .1 * Crouch, -1. + .94 * Crouch);
    FVector Up(-.035, .06 + .27 * Crouch, 1.);

    // Reach around the shoulder when drawing or putting the staff away.
    const double Arc = 4. * ReachBack * (1. - ReachBack);
    Target = FMath::Lerp(Target, FVector(-36., -15., 126.), ReachBack) + FVector(-13., 0., 8.) * Arc;
    Bend = FMath::Lerp(Bend, FVector(.28, -1., -.45), ReachBack);
    Up = FMath::Lerp(Up, FVector(-.32, .16, 1.), ReachBack);

    // Lay the shaft alongside the body through a full-body roll. Both
    // ends must clear the floor even as the shoulder passes below the hip.
    FVector Side = Start + FVector(-38., -8., -23.);
    Side.Z = FMath::Max(Side.Z, 30.);
    Target = FMath::Lerp(Target, Side, Tuck);
    Bend = FMath::Lerp(Bend, FVector(-.25, -1., 0.), Tuck);
    Up = FMath::Lerp(Up, FVector(0., 1., .15), Tuck);
    AnimationCore::SolveTwoBoneIK(Pose[Shoulder], Pose[Elbow], Pose[Wrist], Start + Bend, Target, false, 1., 1.);

    // Manny's right arm runs down local -X and hinges around local Z.
    const FVector Arm = Pose[Elbow].GetLocation() - Start;
    const FVector Forearm = Pose[Wrist].GetLocation() - Pose[Elbow].GetLocation();
    const FVector Hinge = FVector::CrossProduct(Arm, Forearm);
    if (!Hinge.IsNearlyZero())
    {
        Pose[Shoulder].SetRotation(FRotationMatrix::MakeFromXZ(-Arm, Hinge).ToQuat());
        Pose[Elbow].SetRotation(FRotationMatrix::MakeFromXZ(-Forearm, Hinge).ToQuat());
    }
    for (int32 I : Upper) Pose[I] = Pose[I].GetRelativeTransform(OldUpper) * Pose[Shoulder];

    // Face the palm inward. Distribute pronation along the forearm.
    const FQuat Staff = FRotationMatrix::MakeFromZY(Up, Forearm).ToQuat();
    const FQuat Hand = (Staff * HandOffset().GetRotation().Inverse()).GetNormalized();
    Pose[Wrist].SetRotation(Hand);
    const auto& Ref = Skeleton.GetRefBonePose();
    const FQuat Neutral = Pose[Elbow].GetRotation() * Ref[Wrist].GetRotation();
    FQuat Swing, Twist;
    (Hand * Neutral.Inverse()).ToSwingTwist(Forearm.GetSafeNormal(), Swing, Twist);
    for (int32 I : Lower)
    {
        Pose[I] = Ref[I] * Pose[Elbow];
        const double Along = Ref[I].GetLocation().X / Ref[Wrist].GetLocation().X;
        Pose[I].SetRotation(FQuat::Slerp(FQuat::Identity, Twist, Along) * Pose[I].GetRotation());
    }

    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Fingers)); ++I)
    {
        const int32 Index = Joints[I];
        FTransform Joint = Ref[Index];
        Joint.SetRotation(Fingers[I].Rotation.GetNormalized());
        Pose[Index] = Joint * Pose[Skeleton.GetParentIndex(Index)];
    }
}
}
