#include "Game/EFPForgeNpcAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "BonePose.h"
#include "TwoBoneIK.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Core/EFPTuning.h"

FEFPForgeStrikeTimes FEFPForgeStrikeTimes::Get()
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPForgeStrikeTimes S;
	S.Raise = FMath::Max(0.02f, T.ForgeStrikeRaise);
	S.Fall = FMath::Max(0.02f, T.ForgeStrikeFall);
	S.Bounce = FMath::Max(0.02f, T.ForgeStrikeBounce);
	S.Again = FMath::Max(0.02f, T.ForgeStrikeAgain);
	S.Back = FMath::Max(0.02f, T.ForgeStrikeBack);
	return S;
}

void UEFPForgeNpcAnimInstance::Setup(UAnimSequence* InLoop)
{
	Loop = InLoop;
	const USkeletalMeshComponent* C = GetSkelMeshComponent();
	const USkeletalMesh* M = C ? C->GetSkeletalMeshAsset() : nullptr;
	if (!M) return;
	bSetUp = true;
	const FReferenceSkeleton& Ref = M->GetRefSkeleton();
	const FString& Side = FEFPTuning::Get().ForgeHammerArm;
	Input.UpperArm = Ref.FindBoneIndex(FName(*(TEXT("upperarm_") + Side)));
	Input.LowerArm = Ref.FindBoneIndex(FName(*(TEXT("lowerarm_") + Side)));
	Input.Hand = Ref.FindBoneIndex(FName(*(TEXT("hand_") + Side)));
	Input.Spine[0] = Ref.FindBoneIndex(TEXT("spine_01"));
	Input.Spine[1] = Ref.FindBoneIndex(TEXT("spine_02"));
	Input.Spine[2] = Ref.FindBoneIndex(TEXT("spine_03"));
	int32 F = 0;
	for (const TCHAR* Finger : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") })
		for (int32 J = 1; J <= 3; J++)
			Input.Fingers[F++] = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%02d_%s"), Finger, J, *Side)));
	Input.Thumb[0] = Ref.FindBoneIndex(FName(*(TEXT("thumb_02_") + Side)));
	Input.Thumb[1] = Ref.FindBoneIndex(FName(*(TEXT("thumb_03_") + Side)));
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

namespace
{
	/** The four poses a strike goes through. */
	enum class EForgeKey : uint8 { Idle, Cocked, Hit, Bounce };

	/** Where in the two strikes Time is: from key A to key B, U of the way (0..1, not eased). */
	struct FForgeSegment
	{
		EForgeKey A = EForgeKey::Idle;
		EForgeKey B = EForgeKey::Idle;
		float U = 0.f;
	};

	FForgeSegment SegmentAt(float Time, const FEFPForgeStrikeTimes& S)
	{
		const struct { EForgeKey A, B; float Len; } Parts[] = {
			{ EForgeKey::Idle, EForgeKey::Cocked, S.Raise }, { EForgeKey::Cocked, EForgeKey::Hit, S.Fall }, { EForgeKey::Hit, EForgeKey::Bounce, S.Bounce },
			{ EForgeKey::Bounce, EForgeKey::Cocked, S.Again }, { EForgeKey::Cocked, EForgeKey::Hit, S.Fall }, { EForgeKey::Hit, EForgeKey::Bounce, S.Bounce },
			{ EForgeKey::Bounce, EForgeKey::Idle, S.Back } };
		float At = 0.f;
		for (const auto& P : Parts)
		{
			if (Time < At + P.Len) return { P.A, P.B, FMath::Clamp((Time - At) / P.Len, 0.f, 1.f) };
			At += P.Len;
		}
		return {};
	}

	float Smooth(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }
}

bool FEFPForgeNpcProxy::Evaluate(FPoseContext& Output)
{
	if (Loop)
	{
		FAnimationPoseData Data = { Output.Pose, Output.Curve, Output.CustomAttributes };
		Loop->GetAnimationPose(Data, FAnimExtractContext((double)In.LoopTime, false, {}, true));
	}
	else Output.ResetToRefPose();

	// Her fingers closed round the handle, always (the idle's open hand held the hammer on a flat palm): each joint
	// turned about its own bending axis.
	if (!In.HeadLocal.IsNearlyZero(1.0))
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		auto Curl = [&](int32 MeshBone, float Deg)
		{
			if (MeshBone == INDEX_NONE || FMath::Abs(Deg) < 0.01f) return;
			const FCompactPoseBoneIndex B = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
			if (B.GetInt() == INDEX_NONE) return;
			FTransform& L = Output.Pose[B];
			L.SetRotation((L.GetRotation() * FQuat(FVector(0.0, 0.0, 1.0), FMath::DegreesToRadians(Deg))).GetNormalized());
		};
		for (const int32 B : In.Fingers) Curl(B, T.ForgeGripCurl);
		for (const int32 B : In.Thumb) Curl(B, T.ForgeGripThumb);
	}

	const FEFPForgeStrikeTimes Times = FEFPForgeStrikeTimes::Get();
	const bool bStriking = In.StrikeTime >= 0.f && In.StrikeTime < Times.Total();
	if (bStriking && In.UpperArm != INDEX_NONE && In.LowerArm != INDEX_NONE && In.Hand != INDEX_NONE)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		auto C = [&BC](int32 MeshBone) { return MeshBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone)); };
		const FCompactPoseBoneIndex Upper = C(In.UpperArm), Lower = C(In.LowerArm), Hand = C(In.Hand);
		if (Upper.GetInt() != INDEX_NONE && Lower.GetInt() != INDEX_NONE && Hand.GetInt() != INDEX_NONE)
		{
			const FForgeSegment Seg = SegmentAt(In.StrikeTime, Times);
			// How far along each part of her is between the segment's two keys: the hand leads the blow, the hammer's
			// head lags and snaps through at the end (the wrist), the body follows the hand.
			float HandU = Smooth(Seg.U), HeadU = HandU, BodyU = HandU;
			if (Seg.A == EForgeKey::Cocked && Seg.B == EForgeKey::Hit)
			{
				// (the head's lag kept mild: with a cube most of its way fell in the blow's last frame)
				HandU = FMath::Pow(Seg.U, 1.6f);
				HeadU = FMath::Pow(Seg.U, 2.2f);
				BodyU = FMath::Pow(Seg.U, 1.4f);
			}
			else if (Seg.A == EForgeKey::Hit)
				HandU = HeadU = BodyU = 1.f - FMath::Square(1.f - Seg.U); // (off the anvil fast, then slowing)
			// (0 in the idle, 1 anywhere in the strikes: how much of the strike's own elbow line is used)
			const float In01 = Seg.A == EForgeKey::Idle ? HandU : Seg.B == EForgeKey::Idle ? 1.f - HandU : 1.f;

			FCSPose<FCompactPose> CS;
			CS.InitPose(Output.Pose);

			// The spine: leaning back and turned away cocked, forward and into it on the blow (her mesh faces +Y, up +Z).
			const float Side = CS.GetComponentSpaceTransform(Upper).GetLocation().X >= 0.0 ? 1.f : -1.f;
			auto Lean = [&T](EForgeKey K) { return K == EForgeKey::Cocked ? -T.ForgeStrikeLeanBack : K == EForgeKey::Hit ? T.ForgeStrikeLean : K == EForgeKey::Bounce ? T.ForgeStrikeLean * 0.8f : 0.f; };
			auto Twist = [&T](EForgeKey K) { return K == EForgeKey::Cocked ? T.ForgeStrikeTwist : K == EForgeKey::Hit ? -T.ForgeStrikeTwist * 0.7f : K == EForgeKey::Bounce ? -T.ForgeStrikeTwist * 0.5f : 0.f; };
			const float LeanDeg = FMath::Lerp(Lean(Seg.A), Lean(Seg.B), BodyU), TwistDeg = FMath::Lerp(Twist(Seg.A), Twist(Seg.B), BodyU);
			int32 Spines = 0;
			for (const int32 B : In.Spine) Spines += C(B).GetInt() != INDEX_NONE ? 1 : 0;
			if (Spines > 0 && (FMath::Abs(LeanDeg) > 0.01f || FMath::Abs(TwistDeg) > 0.01f))
			{
				const float L = FMath::DegreesToRadians(LeanDeg / Spines), W = FMath::DegreesToRadians(TwistDeg / Spines);
				// forward: her up toward +Y; turned away: the hammer shoulder toward -Y
				const FQuat QLean = FQuat::FindBetweenNormals(FVector::UpVector, FVector(0.0, FMath::Sin(L), FMath::Cos(L)));
				const FQuat QTwist = FQuat::FindBetweenNormals(FVector(Side, 0.0, 0.0), FVector(Side * FMath::Cos(W), -FMath::Sin(W), 0.0));
				const FQuat Q = QLean * QTwist;
				for (const int32 B : In.Spine)
				{
					const FCompactPoseBoneIndex Bone = C(B);
					if (Bone.GetInt() == INDEX_NONE) continue;
					FTransform Tf = CS.GetComponentSpaceTransform(Bone);
					Tf.SetRotation((Q * Tf.GetRotation()).GetNormalized());
					const FBoneTransform One[1] = { FBoneTransform(Bone, Tf) };
					CS.SafeSetCSBoneTransforms(MakeArrayView(One, 1));
				}
			}

			// The arm as the body now carries it: the idle's hand and the line its hammer lies along.
			FTransform U = CS.GetComponentSpaceTransform(Upper);
			FTransform L = CS.GetComponentSpaceTransform(Lower);
			FTransform H = CS.GetComponentSpaceTransform(Hand);
			const FVector Shoulder = U.GetLocation();
			const bool bHammer = !In.HeadLocal.IsNearlyZero(1.0);
			const float Len = bHammer ? (float)In.HeadLocal.Size() : 20.f;
			const FVector HeadDirLocal = bHammer ? In.HeadLocal.GetSafeNormal() : H.GetRotation().UnrotateVector((H.GetLocation() - L.GetLocation()).GetSafeNormal());
			const FVector IdleHand = H.GetLocation();
			const FVector IdleAxis = H.GetRotation().RotateVector(HeadDirLocal).GetSafeNormal();

			// Cocked: the fist up beside her head, the hammer standing up and back from it.
			const FVector CockedHand = Shoulder + FVector(Side * T.ForgeStrikeCockOut, T.ForgeStrikeCockFwd, T.ForgeStrikeCockUp);
			const FVector CockedAxis = FVector(Side * T.ForgeStrikeCockLean, -T.ForgeStrikeCockTilt, 1.0).GetSafeNormal();
			// The blow: the head on the target, the fist a hammer's length from it toward where her hand is at ease - out
			// to her side, forward and a little under the shoulder - so the handle comes in at a slant from her side.
			// (The anvil's top is at her chest, 141 cm against a shoulder at 144: a hammer brought straight down in front
			// of her put the fist before her face with the arm folded up.)
			const FVector Ease = Shoulder + FVector(Side * T.ForgeStrikeHandOut, T.ForgeStrikeHandFwd, -T.ForgeStrikeHandDown);
			const FVector HitAxis = (In.Target - Ease).GetSafeNormal(1e-3, FVector(0.0, 1.0, 0.0));
			const FVector HitHand = In.Target - HitAxis * Len;
			// The bounce: the head thrown back up off the anvil, the hand hardly moving.
			const FVector BounceAxis = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(HitAxis, CockedAxis), T.ForgeStrikeBounceTurn).RotateVector(HitAxis);
			const FVector BounceHand = HitHand + FVector(0.0, 0.0, T.ForgeStrikeBounceUp);

			auto HandOf = [&](EForgeKey K) { return K == EForgeKey::Cocked ? CockedHand : K == EForgeKey::Hit ? HitHand : K == EForgeKey::Bounce ? BounceHand : IdleHand; };
			auto AxisOf = [&](EForgeKey K) { return K == EForgeKey::Cocked ? CockedAxis : K == EForgeKey::Hit ? HitAxis : K == EForgeKey::Bounce ? BounceAxis : IdleAxis; };
			const FVector HandAt = FMath::Lerp(HandOf(Seg.A), HandOf(Seg.B), HandU);
			const FVector Axis = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(AxisOf(Seg.A), AxisOf(Seg.B)), HeadU).RotateVector(AxisOf(Seg.A)).GetSafeNormal();

			// The arm by two-bone IK, its elbow out to her side and down (eased in from where the idle holds it).
			const FQuat LowerWas = L.GetRotation();
			const FQuat HandWas = H.GetRotation();
			const FVector Natural = L.GetLocation() + (L.GetLocation() - (U.GetLocation() + H.GetLocation()) * 0.5);
			const FVector Elbow = Shoulder + FVector(Side * T.ForgeStrikeElbowOut, T.ForgeStrikeElbowFwd, -T.ForgeStrikeElbowDown);
			AnimationCore::SolveTwoBoneIK(U, L, H, FMath::Lerp(Natural, Elbow, In01), HandAt, false, 1.0, 1.0);
			// The hand goes with the forearm, then turns the least it must for the hammer to lie along its line.
			const FQuat Carried = ((L.GetRotation() * LowerWas.Inverse()) * HandWas).GetNormalized();
			const FVector Lies = Carried.RotateVector(HeadDirLocal).GetSafeNormal();
			H.SetRotation((FQuat::FindBetweenNormals(Lies, Axis) * Carried).GetNormalized());
			const FBoneTransform Arm[3] = { FBoneTransform(Upper, U), FBoneTransform(Lower, L), FBoneTransform(Hand, H) };
			CS.SafeSetCSBoneTransforms(MakeArrayView(Arm, 3));
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
		}
	}
	Output.Pose.NormalizeRotations();
	return true;
}
