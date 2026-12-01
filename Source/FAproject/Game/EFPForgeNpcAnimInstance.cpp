#include "Game/EFPForgeNpcAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Core/EFPTuning.h"

void UEFPForgeNpcAnimInstance::Setup(UAnimSequence* InLoop)
{
	Loop = InLoop;
	const USkeletalMeshComponent* C = GetSkelMeshComponent();
	const USkeletalMesh* M = C ? C->GetSkeletalMeshAsset() : nullptr;
	if (!M) return;
	const FReferenceSkeleton& Ref = M->GetRefSkeleton();
	const FString& Side = FEFPTuning::Get().ForgeHammerArm;
	Input.UpperArm = Ref.FindBoneIndex(FName(*(TEXT("upperarm_") + Side)));
	Input.LowerArm = Ref.FindBoneIndex(FName(*(TEXT("lowerarm_") + Side)));
	Input.Hand = Ref.FindBoneIndex(FName(*(TEXT("hand_") + Side)));
}

void UEFPForgeNpcAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (Loop && Loop->GetPlayLength() > 0.f) Input.LoopTime = FMath::Fmod(Input.LoopTime + DeltaSeconds, Loop->GetPlayLength());
}

FAnimInstanceProxy* UEFPForgeNpcAnimInstance::CreateAnimInstanceProxy()
{
	return new FEFPForgeNpcProxy(this);
}

void UEFPForgeNpcAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FEFPForgeNpcProxy*>(InProxy);
}

void FEFPForgeNpcProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UEFPForgeNpcAnimInstance* I = CastChecked<UEFPForgeNpcAnimInstance>(InAnimInstance);
	Loop = I->Loop;
	In = I->Input;
}

bool FEFPForgeNpcProxy::Evaluate(FPoseContext& Output)
{
	if (Loop)
	{
		FAnimationPoseData Data = { Output.Pose, Output.Curve, Output.CustomAttributes };
		Loop->GetAnimationPose(Data, FAnimExtractContext((double)In.LoopTime, false, {}, true));
	}
	else Output.ResetToRefPose();
	if (In.UpperArm != INDEX_NONE && In.LowerArm != INDEX_NONE && In.Hand != INDEX_NONE && In.Weight > 1e-3f && !In.Dir.IsNearlyZero())
	{
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Upper = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(In.UpperArm));
		const FCompactPoseBoneIndex Lower = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(In.LowerArm));
		const FCompactPoseBoneIndex Hand = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(In.Hand));
		if (Upper.GetInt() != INDEX_NONE && Lower.GetInt() != INDEX_NONE && Hand.GetInt() != INDEX_NONE)
		{
			FCSPose<FCompactPose> CS;
			CS.InitPose(Output.Pose);
			FTransform U = CS.GetComponentSpaceTransform(Upper);
			FTransform L = CS.GetComponentSpaceTransform(Lower);
			FTransform H = CS.GetComponentSpaceTransform(Hand);
			// the whole arm turned about the shoulder so the hand lies along Dir from it (the elbow as the idle has it)
			const FVector Shoulder = U.GetLocation();
			const FVector Now = (H.GetLocation() - Shoulder).GetSafeNormal();
			const FQuat Q = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Now, In.Dir.GetSafeNormal()), In.Weight);
			auto Turn = [&](FTransform& T)
			{
				T.SetLocation(Shoulder + Q.RotateVector(T.GetLocation() - Shoulder));
				T.SetRotation((Q * T.GetRotation()).GetNormalized());
			};
			Turn(U);
			Turn(L);
			Turn(H);
			TArray<FBoneTransform> Set = { FBoneTransform(Upper, U), FBoneTransform(Lower, L), FBoneTransform(Hand, H) };
			CS.SafeSetCSBoneTransforms(Set);
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
		}
	}
	Output.Pose.NormalizeRotations();
	return true;
}
