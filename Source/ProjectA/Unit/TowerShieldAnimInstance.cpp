#include "Unit/TowerShieldAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TwoBoneIK.h"
#include "Game/Run/RunEquipmentCatalog.h"

namespace
{
    struct FShieldArm
    {
        FCompactPoseBoneIndex Hand;
        FCompactPoseBoneIndex Elbow;
        FCompactPoseBoneIndex Shoulder;
        FTransform Upper;
        FTransform Lower;
        FTransform Wrist;

        bool Read(FCSPose<FCompactPose>& Pose, FName HandName)
        {
            const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
            Hand = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(HandName)));
            if (!Hand.IsValid()) return false;
            Elbow = Bones.GetParentBoneIndex(Hand);
            if (!Elbow.IsValid()) return false;
            Shoulder = Bones.GetParentBoneIndex(Elbow);
            if (!Shoulder.IsValid()) return false;
            Upper = Pose.GetComponentSpaceTransform(Shoulder);
            Lower = Pose.GetComponentSpaceTransform(Elbow);
            Wrist = Pose.GetComponentSpaceTransform(Hand);
            return true;
        }

        // Limit both arms to a shared reach so the support hand stays on the shield through the strike.
        // 타격 중 받치는 손이 떨어지지 않도록 양팔이 모두 닿는 거리로 방패를 제한합니다.
        double Reach(const FVector& Target) const
        {
            const double Length = FVector::Distance(Upper.GetLocation(), Lower.GetLocation()) + FVector::Distance(Lower.GetLocation(), Wrist.GetLocation()) - 0.5;
            const FVector Delta = Target - Upper.GetLocation();
            return FMath::Sqrt(FMath::Max(0.0, Length * Length - Delta.X * Delta.X - Delta.Z * Delta.Z)) - Delta.Y;
        }

        void Solve(FCompactPose& Output, const FVector& Target, const FQuat& Rotation, double Side)
        {
            const FVector Pole = Upper.GetLocation() + FVector(Side * 32.0, -20.0, -65.0);
            const FTransform Parent = Output[Shoulder].Inverse() * Upper;
            AnimationCore::SolveTwoBoneIK(Upper, Lower, Wrist, Pole, Target, false, 1.0, 1.0);
            Wrist.SetRotation(Rotation);
            Output[Shoulder] = Upper.GetRelativeTransform(Parent);
            Output[Elbow] = Lower.GetRelativeTransform(Upper);
            Output[Hand] = Wrist.GetRelativeTransform(Lower);
        }
    };

    struct FTowerShieldProxy final : FAnimInstanceProxy
    {
        explicit FTowerShieldProxy(UTowerShieldAnimInstance* Instance)
            : FAnimInstanceProxy(Instance), Guard(Instance->GuardFromShoulders), Support(Instance->SupportFromGrip), Thrust(Instance->ThrustDistance)
        {
        }

        virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* Root) override
        {
            EvaluateAnimationNode_WithRoot(Output, Root);
            FCSPose<FCompactPose> Pose;
            Pose.InitPose(Output.Pose);
            FShieldArm Left;
            FShieldArm Right;
            if (!Left.Read(Pose, TEXT("hand_l")) || !Right.Read(Pose, TEXT("hand_r"))) return true;

            // Follow the authored left-arm drive while retaining the lean, footwork and recovery of the incoming pose.
            // 원본 동작의 상체 기울기와 발놀림, 복귀를 유지하고 왼팔이 뻗는 만큼 방패를 밀어냅니다.
            const FVector Center = (Left.Upper.GetLocation() + Right.Upper.GetLocation()) * 0.5;
            const double Drive = FMath::SmoothStep(23.0, 62.0, Left.Wrist.GetLocation().Y - Center.Y);
            const FVector Handle = Center + Guard + FVector(0.0, 0.0, 30.0 * Drive);
            static const FTransform Grip = URunEquipmentCatalog::GetShieldHand(true);
            static const FTransform Brace = URunEquipmentCatalog::GetShieldHand(false);
            const FVector L = Handle + Grip.GetTranslation();
            const FVector R = Handle + Support + Brace.GetTranslation();
            const FVector Push(0.0, FMath::Min3(Thrust * Drive, Left.Reach(L), Right.Reach(R)), 0.0);
            Left.Solve(Output.Pose, L + Push, Grip.GetRotation(), 1.0);
            Right.Solve(Output.Pose, R + Push, Brace.GetRotation(), -1.0);
            return true;
        }

        FVector Guard;
        FVector Support;
        double Thrust;
    };
}

FAnimInstanceProxy* UTowerShieldAnimInstance::CreateAnimInstanceProxy()
{
    return new FTowerShieldProxy(this);
}
