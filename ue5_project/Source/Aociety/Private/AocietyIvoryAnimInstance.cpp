// Copyright Aociety. All rights reserved.

#include "AocietyIvoryAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    // In mesh space forward is +Y, up is +Z. Angles here are relative to the
    // authored pose so the Blender bone rolls don't determine the bending axes.
    FQuat Pitch(float Degrees) { return FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Degrees)); }
    FQuat Roll(float Degrees)  { return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Degrees)); }
    FQuat Twist(float Degrees) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees)); }

    struct FLimb
    {
        FName UpperArm, LowerArm, Thigh, Calf, Foot;
    };

    const FLimb Limbs[] = {
        {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")},
        {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}
    };

    struct FIvoryProxy final : FAnimInstanceProxy
    {
        explicit FIvoryProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        float Phase = 0.f;
        float Breath = 0.f;
        float Motion = 0.f;
        float Run = 0.f;
        float Air = 0.f;
        float Landing = 0.f;
        float Rise = 0.f;
        float Stride = 0.f;
        float Turn = 0.f;
        float LastYaw = 0.f;
        bool bWasFalling = false;
        bool bHasYaw = false;

        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            const ACharacter* Owner = Cast<ACharacter>(Instance->TryGetPawnOwner());
            if (!Owner || Dt <= 0.f) return;

            const FVector Velocity = Owner->GetVelocity();
            const float Speed = Velocity.Size2D();
            const bool bFalling = Owner->GetCharacterMovement()->IsFalling();
            const float Yaw = Owner->GetActorRotation().Yaw;
            const float YawRate = bHasYaw ? FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt : 0.f;
            LastYaw = Yaw;
            bHasYaw = true;
            Turn = FMath::FInterpTo(Turn, FMath::Clamp(YawRate / 460.f, -1.f, 1.f), Dt, 8.f);
            if (bWasFalling && !bFalling) Landing = 1.f;
            bWasFalling = bFalling;
            Landing = FMath::FInterpTo(Landing, 0.f, Dt, 8.f);
            Air = FMath::FInterpTo(Air, bFalling ? 1.f : 0.f, Dt, 17.f);
            Rise = FMath::FInterpTo(Rise, FMath::Clamp(float(Velocity.Z / 450.), -1.f, 1.f), Dt, 10.f);
            Motion = FMath::FInterpTo(Motion, FMath::Clamp(Speed / 120.f, 0.f, 1.f), Dt, 13.f);
            Run = FMath::FInterpTo(Run, FMath::SmoothStep(155.f, 370.f, Speed), Dt, 10.f);
            // Match the horizontal foot velocity to movement at mid-stance.
            const float Cadence = FMath::Clamp(0.62f + Speed * 0.0028f, 0.6f, 1.85f);
            Stride = FMath::FInterpTo(Stride, Speed / (UE_TWO_PI * Cadence), Dt, 15.f);
            Phase = FMath::Fmod(Phase + UE_TWO_PI * Cadence * Dt * (1.f - Air) * Motion, UE_TWO_PI);
            Breath = FMath::Fmod(Breath + Dt * 1.9f, UE_TWO_PI);
        }

        virtual bool Evaluate(FPoseContext& Output) override;
    };

    // Two-link solve in the sagittal plane of each leg, with a forward knee pole.
    FVector KneeForAnkle(FVector Offset, double Upper, double Lower)
    {
        const double D = FMath::Clamp(Offset.Size(), FMath::Abs(Upper - Lower) + 0.01, Upper + Lower - 0.01);
        const FVector Axis = Offset.GetSafeNormal();
        const FVector Bend = FVector::VectorPlaneProject(FVector::YAxisVector, Axis).GetSafeNormal();
        const double Along = (D*D + Upper*Upper - Lower*Lower) / (2.*D);
        return Axis * Along + Bend * FMath::Sqrt(FMath::Max(0., Upper*Upper - Along*Along));
    }

    bool FIvoryProxy::Evaluate(FPoseContext& Output)
    {
        Output.ResetToRefPose();
        const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
        FCSPose<FCompactPose> Rest;
        Rest.InitPose(Output.Pose);
        auto Index = [&Bones](FName Name)
        {
            return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
        };
        auto Rotate = [&](FCompactPoseBoneIndex Bone, const FQuat& Delta)
        {
            if (!Bone.IsValid()) return;
            const FQuat Ref = Rest.GetComponentSpaceTransform(Bone).GetRotation();
            Output.Pose[Bone].ConcatenateRotation(Ref.Inverse() * Delta * Ref);
            Output.Pose[Bone].NormalizeRotation();
        };

        const auto Pelvis = Index(TEXT("pelvis"));
        if (!Pelvis.IsValid() || !Output.Pose.GetParentBoneIndex(Pelvis).IsValid()) return true;
        const float Wave = FMath::Sin(Phase);
        const float Bounce = FMath::Cos(2.f * Phase);
        const float Inhale = FMath::Sin(Breath);
        const float Ground = Motion * (1.f - Air);
        const float Dip = Ground * (2.1f + 2.1f * Run + (0.85f + 1.55f * Run) * Bounce);
        const FVector Shift(1.45f * Ground * FMath::Cos(Phase), 0.f, -0.45f - Dip - 5.f * Landing);
        const auto Root = Output.Pose.GetParentBoneIndex(Pelvis);
        Output.Pose[Pelvis].AddToTranslation(Rest.GetComponentSpaceTransform(Root).InverseTransformVector(Shift));

        const float Lean = -7.f * Run - 3.f * Air - 6.f * Landing;
        const float Swing = Ground * Wave;
        const FQuat Chest = Twist(6.f * Swing) * Roll(-6.f * Turn) * Pitch(Lean + 0.85f * Inhale);
        Rotate(Index(TEXT("spine_01")), Chest);
        Rotate(Index(TEXT("neck_01")), Chest.Inverse() * Twist(5.f * Turn) * Pitch(0.32f * Lean - 0.6f * Inhale));
        Rotate(Index(TEXT("pony_01")), Pitch(-12.f * Run + 5.f * Ground * Bounce + 10.f * Rise + Inhale)
            * Roll(10.f * Turn + 4.f * Swing));
        Rotate(Index(TEXT("pony_02")), Pitch(-7.f * Run + 6.f * Ground * FMath::Sin(2.f * Phase) + 6.f * Rise));

        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FLimb& Limb = Limbs[Side];
            const auto Thigh = Index(Limb.Thigh);
            const auto Calf = Index(Limb.Calf);
            const auto Foot = Index(Limb.Foot);
            if (!Thigh.IsValid() || !Calf.IsValid() || !Foot.IsValid()) continue;
            const FVector Hip = Rest.GetComponentSpaceTransform(Thigh).GetLocation();
            const FVector Knee = Rest.GetComponentSpaceTransform(Calf).GetLocation();
            const FVector Ankle = Rest.GetComponentSpaceTransform(Foot).GetLocation();
            const float Sign = Side == 0 ? 1.f : -1.f;
            const float Out = FMath::Sign(Hip.X);

            // Relax the reference A-pose and swing the arm opposite its leg.
            const float ArmAngle = -4.f - 11.f * Run + Sign * (Swing * (14.f + 23.f * Run) - 21.f * Air);
            Rotate(Index(Limb.UpperArm), Pitch(ArmAngle) * Roll(Out * (15.f - 3.f * Run - 14.f * Air)));
            Rotate(Index(Limb.LowerArm), Pitch(9.f + 38.f * Run + 14.f * Air + 1.1f * Inhale));

            const float S = Sign * Wave;
            const float C = Sign * FMath::Cos(Phase);
            // Lift the heel on the backswing and extend before contact. This
            // keeps the leading thigh below the flared front of the skirt.
            const float Lift = FMath::SmoothStep(-0.24f, 0.91f, -C + 0.52f * S);
            const float Trail = FMath::Max(0.f, S);
            const float Raise = Lift * (5.f + 6.f * Run + Trail * 9.f * Run);
            const float Toe = (Lift * (-14.f - 20.f * Run) - Trail * 16.f * Run
                + FMath::Max(0.f, -S) * 11.f) * Ground;
            const FVector Step(Out * (8.8f - 3.4f * Motion), Ankle.Y - Stride * S * (1.f - 0.16f*S*S),
                Ankle.Z + Motion * Raise + FMath::Abs(Toe) * 0.125f);
            const FVector Jump(Out * 7.f, Ankle.Y + Sign * 13.f - 6.f, Ankle.Z + 10.f + 4.f * Rise + Sign * 2.f);
            const FVector Target = FMath::Lerp(Step, Jump, Air) - Hip - Shift;
            const FVector Upper = Knee - Hip;
            const FVector Lower = Ankle - Knee;
            const FVector Bent = KneeForAnkle(Target, Upper.Size(), Lower.Size());
            const FQuat ThighRotation = FQuat::FindBetweenNormals(Upper.GetSafeNormal(), Bent.GetSafeNormal());
            const FQuat ShinRotation = FQuat::FindBetweenNormals(Lower.GetSafeNormal(), (Target - Bent).GetSafeNormal());
            Rotate(Thigh, ThighRotation);
            Rotate(Calf, ThighRotation.Inverse() * ShinRotation);
            Rotate(Foot, ShinRotation.Inverse() * Pitch(Toe - Air * (21.f + 10.f * Rise)));
        }
        return true;
    }
}

FAnimInstanceProxy* UAocietyIvoryAnimInstance::CreateAnimInstanceProxy()
{
    return new FIvoryProxy(this);
}
