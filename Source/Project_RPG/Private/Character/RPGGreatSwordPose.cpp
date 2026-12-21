#include "Character/RPGGreatSwordPose.h"

#include "ReferenceSkeleton.h"

namespace RPGGreatSwordPose
{
namespace
{
    // LongSword at scale 2, relative to hand_r via WeaponHandSocket (centimetres).
    const FVector Palm(-5.70558, 4.32040, -0.46129);
    const FVector Axis = FVector(-0.321388, 0.116974, 0.939695).GetSafeNormal();
    constexpr double Spacing = 18.0;

    // Parent-space rotations fitted to the oval grip. Manny mirrors finger
    // translations, so both sides use the same local rotations.
    struct FJoint
    {
        FName Left, Right;
        FQuat Rotation;
    };

    const FJoint Grasp[] = {
        { TEXT("index_metacarpal_l"), TEXT("index_metacarpal_r"), FQuat(0.0269018, -0.0028461, -0.1049928, 0.994105) },
        { TEXT("index_01_l"), TEXT("index_01_r"), FQuat(0.0709973, -0.1422388, -0.4580547, 0.8745933) },
        { TEXT("index_02_l"), TEXT("index_02_r"), FQuat(-0.0395524, -0.0097685, -0.4552818, 0.8894148) },
        { TEXT("index_03_l"), TEXT("index_03_r"), FQuat(0.0128938, 0.0042652, -0.3877124, 0.9216803) },
        { TEXT("middle_metacarpal_l"), TEXT("middle_metacarpal_r"), FQuat(0.0612402, -0.0559161, -0.0797527, 0.9933592) },
        { TEXT("middle_01_l"), TEXT("middle_01_r"), FQuat(0.0536519, -0.1523067, -0.6017019, 0.7822269) },
        { TEXT("middle_02_l"), TEXT("middle_02_r"), FQuat(-0.1049014, -0.0440813, -0.3824785, 0.9169312) },
        { TEXT("middle_03_l"), TEXT("middle_03_r"), FQuat(0.0073832, 0.0625625, -0.4558903, 0.8878037) },
        { TEXT("ring_metacarpal_l"), TEXT("ring_metacarpal_r"), FQuat(0.0978417, -0.1642897, -0.0763551, 0.9785733) },
        { TEXT("ring_01_l"), TEXT("ring_01_r"), FQuat(-0.0491631, -0.114319, -0.6170773, 0.7770005) },
        { TEXT("ring_02_l"), TEXT("ring_02_r"), FQuat(-0.0412877, -0.0050131, -0.4429037, 0.895604) },
        { TEXT("ring_03_l"), TEXT("ring_03_r"), FQuat(-0.0086604, -0.0084088, -0.2701883, 0.9627318) },
        { TEXT("pinky_metacarpal_l"), TEXT("pinky_metacarpal_r"), FQuat(-0.0547227, -0.2142324, 0.0125904, 0.9751674) },
        { TEXT("pinky_01_l"), TEXT("pinky_01_r"), FQuat(0.0236557, -0.051786, -0.7044376, 0.7074788) },
        { TEXT("pinky_02_l"), TEXT("pinky_02_r"), FQuat(-0.0532053, -0.0136576, -0.1669406, 0.9844356) },
        { TEXT("pinky_03_l"), TEXT("pinky_03_r"), FQuat(-0.0028904, -0.0280066, -0.3191838, 0.9472745) },
        { TEXT("thumb_01_l"), TEXT("thumb_01_r"), FQuat(-0.2806514, 0.385551, -0.4999018, 0.7229684) },
        { TEXT("thumb_02_l"), TEXT("thumb_02_r"), FQuat(-0.0861239, -0.397939, -0.0753614, 0.9102461) },
        { TEXT("thumb_03_l"), TEXT("thumb_03_r"), FQuat(-0.0124397, 0.0304545, -0.2491655, 0.967902) },
    };

    struct FArm
    {
        int32 Clavicle, Shoulder, Elbow, Wrist;
        int32 UpperTwist, UpperTwist2, LowerTwist, LowerTwist2;
        double Sign;
    };

    FVector Separation(const FVector& Point, const FVector& Centre, double Radius)
    {
        const FVector Delta = Point - Centre;
        const double Distance = Delta.Size();
        return Distance < Radius && Distance > UE_SMALL_NUMBER
            ? Delta * (Radius / Distance - 1.) : FVector::ZeroVector;
    }

    // Roll around the hilt, keeping the blade axis and grip points fixed.
    // Let the off hand turn freely on the spin. Only roll the leading hand
    // when the source animation would fold the wrist back on the forearm.
    FQuat RollGrip(FQuat Hand, const FVector& Blade, const FVector& ToGrip, double Side)
    {
        const FVector FingerDirection = Hand.GetAxisX() * Side;
        const FVector Projected = FVector::VectorPlaneProject(ToGrip, Blade);
        if (Projected.IsNearlyZero()) return Hand;
        const double Angle = FMath::Atan2(FVector::DotProduct(Blade,
            FVector::CrossProduct(FingerDirection, Projected)), FVector::DotProduct(FingerDirection, Projected));
        const FVector Forearm = ToGrip + Hand.RotateVector(Palm) * Side;
        const double Bend = FVector::DotProduct(Forearm.GetSafeNormal(), FingerDirection);
        // Ease the lead wrist through a reversal without a jump at +/- pi.
        const double Sine = FMath::Sin(Angle);
        const double Roll = Side > 0. ? Angle - .32 * Sine
            : (1.2 * Sine + .75 * FMath::Atan2(Sine, 1.04 + FMath::Cos(Angle)))
                * FMath::SmoothStep(0., .72, .5 - Bend);
        return (FQuat(Blade, Roll) * Hand).GetNormalized();
    }

    struct FClearance
    {
        FVector Pelvis, Waist, Chest, Head, Hips[2], Knees[2];

        FVector Push(const FVector& Point, double Radius) const
        {
            const auto Capsule = [&](const FVector& Start, const FVector& End, double Width)
            {
                return Separation(Point, FMath::ClosestPointOnSegment(Point, Start, End), Width + Radius);
            };
            return Separation(Point, Head, 15. + Radius)
                + Capsule(Pelvis, Waist, 16.) + Capsule(Waist, Chest, 17.)
                + Capsule(Hips[0], Knees[0], 12.) + Capsule(Hips[1], Knees[1], 12.);
        }
    };

    // Only change rotation about the shoulder and elbow. Keep both measured
    // lengths and use the authored elbow as the pole, even in reverse swings.
    void SolveArm(const FArm& Arm, TArrayView<FTransform> Pose, const FVector& Shoulder,
        const FVector& Target, const FQuat& Orientation, const FVector& OtherPalm,
        const FVector& Out, const FVector& Up, const FClearance& Body)
    {
        const FVector Start = Pose[Arm.Shoulder].GetTranslation();
        const FVector Bend = Pose[Arm.Elbow].GetTranslation();
        const FVector End = Pose[Arm.Wrist].GetTranslation();
        const double Upper = (Bend - Start).Size();
        const double Lower = (End - Bend).Size();
        const FVector Direction = (Target - Shoulder).GetSafeNormal(UE_SMALL_NUMBER, Out);
        const double Reach = FMath::Clamp((Target - Shoulder).Size(),
            FMath::Abs(Upper - Lower) + .03, Upper + Lower - .03);
        const FVector Wrist = Shoulder + Direction * Reach;
        const double Along = (Upper * Upper - Lower * Lower + Reach * Reach) / (2. * Reach);
        const double Height = FMath::Sqrt(FMath::Max(0., Upper * Upper - Along * Along));
        const FVector Centre = Shoulder + Direction * Along;
        FVector Pole = Bend - Shoulder + Out * .45 - Up * .3;
        FVector Elbow = Bend;
        for (int32 Step = 0; Step < 5; ++Step)
        {
            FVector Radial = FVector::VectorPlaneProject(Pole, Direction);
            if (!Radial.Normalize()) Direction.FindBestAxisVectors(Radial, Pole);
            Elbow = Centre + Radial * Height;
            const FVector Away = Separation(FMath::ClosestPointOnSegment(OtherPalm, Elbow, Wrist), OtherPalm, 16.);
            const FVector Fingers = Orientation.GetAxisX() * Arm.Sign;
            const double Fold = .42 - FVector::DotProduct(Fingers, (Wrist - Elbow).GetSafeNormal());
            Pole = Elbow - Centre - Fingers * (12. * FMath::Max(0., Fold))
                + Body.Push(Elbow, 7.) + Body.Push((Elbow + Wrist) * .5, 8.)
                + Away * 3.6 + Out * (.7 * FMath::Max(0., FVector::DotProduct(Shoulder - Elbow, Out) - 8.));
        }

        const auto Swing = [&](int32 Bone, int32 Twist, int32 Twist2, FVector From, FVector To, FQuat Rotation)
        {
            for (int32 Index : {Bone, Twist, Twist2})
            {
                FTransform& T = Pose[Index];
                T.SetTranslation(To + Rotation.RotateVector(T.GetTranslation() - From));
                T.SetRotation((Rotation * T.GetRotation()).GetNormalized());
            }
        };
        Swing(Arm.Shoulder, Arm.UpperTwist, Arm.UpperTwist2, Start, Shoulder,
            FQuat::FindBetweenVectors(Bend - Start, Elbow - Shoulder));
        Swing(Arm.Elbow, Arm.LowerTwist, Arm.LowerTwist2, Bend, Elbow,
            FQuat::FindBetweenVectors(End - Bend, Wrist - Elbow));
        Pose[Arm.Wrist].SetTranslation(Wrist);
        Pose[Arm.Wrist].SetRotation(Orientation);
    }
}

void Apply(const FReferenceSkeleton& Skeleton, TArrayView<FTransform> Pose, float Weight)
{
    if (Weight <= 0.f || Pose.Num() != Skeleton.GetNum()) return;

    bool bComplete = true;
    const auto Bone = [&](FName Name)
    {
        const int32 Index = Skeleton.FindBoneIndex(Name);
        bComplete &= Pose.IsValidIndex(Index);
        return Index;
    };
    const int32 Pelvis = Bone(TEXT("pelvis")), Spine = Bone(TEXT("spine_01"));
    const int32 Waist = Bone(TEXT("spine_03")), Thorax = Bone(TEXT("spine_04"));
    const int32 Chest = Bone(TEXT("spine_05")), Head = Bone(TEXT("head"));
    const int32 Neck = Bone(TEXT("neck_01")), UpperNeck = Bone(TEXT("neck_02"));
    const int32 Hip[] = {Bone(TEXT("thigh_l")), Bone(TEXT("thigh_r"))};
    const int32 Knee[] = {Bone(TEXT("calf_l")), Bone(TEXT("calf_r"))};
    const FArm Arms[] = {
        {Bone(TEXT("clavicle_l")), Bone(TEXT("upperarm_l")), Bone(TEXT("lowerarm_l")), Bone(TEXT("hand_l")),
            Bone(TEXT("upperarm_twist_01_l")), Bone(TEXT("upperarm_twist_02_l")),
            Bone(TEXT("lowerarm_twist_01_l")), Bone(TEXT("lowerarm_twist_02_l")), 1.},
        {Bone(TEXT("clavicle_r")), Bone(TEXT("upperarm_r")), Bone(TEXT("lowerarm_r")), Bone(TEXT("hand_r")),
            Bone(TEXT("upperarm_twist_01_r")), Bone(TEXT("upperarm_twist_02_r")),
            Bone(TEXT("lowerarm_twist_01_r")), Bone(TEXT("lowerarm_twist_02_r")), -1.}
    };
    int32 Fingers[2][UE_ARRAY_COUNT(Grasp)];
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Grasp)); ++I)
    {
        Fingers[0][I] = Bone(Grasp[I].Left);
        Fingers[1][I] = Bone(Grasp[I].Right);
    }
    if (!bComplete) return;

    const FTransform& Right = Pose[Arms[1].Wrist];
    const FTransform& Left = Pose[Arms[0].Wrist];
    // Preserve the reach for the hilt during draw, release and one-handed gestures.
    Weight *= 1.f - FMath::SmoothStep(43.f, 76.f, float(FVector::Dist(Right.GetLocation(), Left.GetLocation())));
    if (Weight <= 0.f) return;

    TArray<FTransform, TInlineAllocator<96>> Goal(Pose.GetData(), Pose.Num());
    const auto Point = [&](int32 Index) { return Goal[Index].GetTranslation(); };
    const FVector Pivot = Point(Pelvis);
    const FVector Torso = (Point(Thorax) - Pivot).GetSafeNormal();
    FVector Opening = FVector::ZeroVector;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Thigh = (Point(Knee[I]) - Point(Hip[I])).GetSafeNormal();
        const double Angle = FMath::Acos(FVector::DotProduct(Thigh, Torso));
        Opening += FVector::CrossProduct(Thigh, Torso).GetSafeNormal()
            * FMath::Max(0., FMath::DegreesToRadians(79.) - Angle);
    }
    // Keep both legs planted. Open the folded hip and limit the extra lumbar
    // flexion of the whirlwind wind-up so the waistband stays below the belt.
    const FQuat Tilt = FQuat::MakeFromRotationVector(Opening.GetClampedToMaxSize(.395));
    const FVector HipsUp = Goal[Pelvis].GetRotation().GetAxisX();
    const FVector AxisBack = FVector::CrossProduct(Torso, HipsUp).GetSafeNormal();
    const double Flexion = FMath::Acos(FVector::DotProduct(Torso, HipsUp));
    const FQuat Lift = FQuat::MakeFromRotationVector(AxisBack *
        FMath::Max(0., Flexion - FMath::DegreesToRadians(51.)));
    const FVector LowerBack = Point(Spine);
    Goal[Pelvis].SetRotation(Tilt * Goal[Pelvis].GetRotation());
    for (int32 I = Spine; I < Goal.Num(); ++I)
    {
        if (I != Spine && !Skeleton.BoneIsChildOf(I, Spine)) continue;
        const FVector Raised = LowerBack + Lift.RotateVector(Point(I) - LowerBack);
        Goal[I].SetTranslation(Pivot + Tilt.RotateVector(Raised - Pivot));
        Goal[I].SetRotation((Tilt * Lift * Goal[I].GetRotation()).GetNormalized());
    }

    const FVector Up = (Point(Chest) - Pivot).GetSafeNormal();
    const FVector Across = (Point(Arms[0].Shoulder) - Point(Arms[1].Shoulder)).GetSafeNormal();
    const FVector HeadCentre = Goal[Head].TransformPositionNoScale(FVector(11., 2., 0.));
    const FClearance Body{Pivot, Point(Waist), Point(Chest), HeadCentre,
        {Point(Hip[0]), Point(Hip[1])}, {Point(Knee[0]), Point(Knee[1])}};

    // Preserve the authored blade direction. Swing the supporting palm onto
    // the handle axis with the minimum rotation so it can still roll around it.
    const FVector Blade = Right.GetRotation().RotateVector(Axis);
    const FQuat Support = FQuat::FindBetweenNormals(Left.GetRotation().RotateVector(-Axis), Blade);
    FVector Centre = Right.TransformPositionNoScale(Palm);
    const FQuat Hands[] = {
        RollGrip(Support * Left.GetRotation(), Blade, Centre - Blade * Spacing - Point(Arms[0].Elbow), 1.),
        RollGrip(Right.GetRotation(), Blade, Centre - Point(Arms[1].Elbow), -1.)
    };
    const FVector Offsets[] = {Hands[0].RotateVector(Palm) - Blade * Spacing, -Hands[1].RotateVector(Palm)};
    FVector Shoulders[2];
    double Reach[2];
    for (int32 I = 0; I < 2; ++I)
    {
        const FArm& Arm = Arms[I];
        const FVector Start = Point(Arm.Shoulder);
        const FVector Anchor = Point(Arm.Clavicle);
        const double CrossBody = FVector::DotProduct(Start - Centre - Offsets[I], Across * Arm.Sign);
        const FQuat Swing(Up, Arm.Sign * .4 * FMath::SmoothStep(17., 38., CrossBody));
        Shoulders[I] = Anchor + Swing.RotateVector(Start - Anchor);
        Goal[Arm.Clavicle].SetRotation(Swing * Goal[Arm.Clavicle].GetRotation());
        // Retain a slight bend even at full extension.
        Reach[I] = (Start - Point(Arm.Elbow)).Size() + (Point(Arm.Elbow) - Point(Arm.Wrist)).Size() - 1.;
        if (Reach[I] <= 12.) return;
    }

    // Project both wrists together. Moving either hand independently here
    // would let the handle slide out of the other hand during the downswing.
    for (int32 Step = 0; Step < 7; ++Step)
    {
        const FVector Correction = Body.Push(Centre, 6.) + Body.Push(Centre - Blade * Spacing, 6.)
            + Body.Push(Centre + Offsets[0], 4.) + Body.Push(Centre + Offsets[1], 4.);
        Centre += Correction.GetClampedToMaxSize(6.) * .55;
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector Delta = Centre + Offsets[I] - Shoulders[I];
            double Limit = Reach[I];
            if (I == 1)
            {
                // If the pommel crosses the leading arm, leave room for the
                // elbow to swing out. A straight arm has no pole clearance.
                const FVector PommelGrip = Centre - Blade * Spacing;
                const FVector Nearest = FMath::ClosestPointOnSegment(PommelGrip, Shoulders[I], Centre + Offsets[I]);
                Limit -= 12. * FMath::SmoothStep(0., 7., 14. - FVector::Dist(PommelGrip, Nearest));
            }
            Centre += Delta.GetClampedToMaxSize(Limit) - Delta;
        }
    }
    for (int32 I = 0; I < 2; ++I)
    {
        SolveArm(Arms[I], Goal, Shoulders[I], Centre + Offsets[I], Hands[I],
            I == 0 ? Centre : Centre - Blade * Spacing, Across * Arms[I].Sign, Up, Body);
        for (int32 J = 0; J < int32(UE_ARRAY_COUNT(Grasp)); ++J)
        {
            const int32 Index = Fingers[I][J];
            FTransform Joint = Skeleton.GetRefBonePose()[Index];
            Joint.SetRotation(Grasp[J].Rotation.GetNormalized());
            Goal[Index] = Joint * Goal[Skeleton.GetParentIndex(Index)];
        }
    }

    // During overhead cuts, tuck away from the solved forearms without
    // shifting either grip point or stretching the neck.
    FVector Dodge = FVector::ZeroVector;
    for (const FArm& Arm : Arms)
    {
        const FVector Nearest = FMath::ClosestPointOnSegment(HeadCentre, Point(Arm.Elbow), Point(Arm.Wrist));
        Dodge += Separation(HeadCentre, Nearest, 20.);
    }
    if (!Dodge.IsNearlyZero())
    {
        const FVector Base = Point(Neck);
        const FVector Offset = HeadCentre - Base;
        const FQuat Turn = FQuat::FindBetweenVectors(Offset, Offset + Dodge.GetClampedToMaxSize(7.));
        for (int32 I : {Neck, UpperNeck, Head})
        {
            Goal[I].SetTranslation(Base + Turn.RotateVector(Point(I) - Base));
            Goal[I].SetRotation((Turn * Goal[I].GetRotation()).GetNormalized());
        }
    }

    // Blend in parent space to avoid shortening limbs. The legs, root motion
    // and independent IK targets stay on the original component transforms.
    if (Weight < 1.f)
    {
        for (int32 I = Goal.Num() - 1; I >= Pelvis; --I)
        {
            if (I != Pelvis && I != Spine && !Skeleton.BoneIsChildOf(I, Spine)) continue;
            const int32 Parent = Skeleton.GetParentIndex(I);
            const FTransform Source = Pose[I].GetRelativeTransform(Pose[Parent]);
            const FTransform Target = Goal[I].GetRelativeTransform(Goal[Parent]);
            Goal[I].Blend(Source, Target, Weight);
        }
    }
    for (int32 I = Pelvis; I < Goal.Num(); ++I)
    {
        if (I != Pelvis && I != Spine && !Skeleton.BoneIsChildOf(I, Spine)) continue;
        Pose[I] = Weight < 1.f ? Goal[I] * Pose[Skeleton.GetParentIndex(I)] : Goal[I];
    }
}
}
