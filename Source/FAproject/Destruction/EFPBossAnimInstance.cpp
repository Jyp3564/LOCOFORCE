#include "Destruction/EFPBossAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AttributesRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "BonePose.h"
#include "TwoBoneIK.h"

// ----- The rig -----

FEFPBossRig FEFPBossRig::Find(const USkeletalMesh* Mesh)
{
	FEFPBossRig R;
	if (!Mesh) return R;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	auto F = [&Ref](const TCHAR* Name) { return Ref.FindBoneIndex(FName(Name)); };
	R.Spine[0] = F(TEXT("Bip001-Spine"));
	R.Spine[1] = F(TEXT("Bip001-Spine1"));
	R.Neck = F(TEXT("Bip001-Neck"));
	R.Head = F(TEXT("D_Head"));
	R.UpperArm = F(TEXT("Bip001-R-UpperArm"));
	R.Forearm = F(TEXT("Bip001-R-Forearm"));
	R.Hand = F(TEXT("Bip001-R-Hand"));
	R.Haft = F(TEXT("B_Weapon_handle"));
	R.LeftArm[0] = F(TEXT("Bip001-L-UpperArm"));
	R.LeftArm[1] = F(TEXT("Bip001-L-Forearm"));
	R.LeftArm[2] = F(TEXT("Bip001-L-Hand"));
	R.Hips = F(TEXT("Bip001"));
	R.Horn[0] = F(TEXT("Clavicle_L"));
	R.Horn[1] = F(TEXT("Clavicle_R"));
	const TCHAR* Legs[2][4] = { { TEXT("Bip001-L-Thigh"), TEXT("Bip001-L-Calf"), TEXT("Bip001-L-HorseLink"), TEXT("Bip001-L-Foot") },
		{ TEXT("Bip001-R-Thigh"), TEXT("Bip001-R-Calf"), TEXT("Bip001-R-HorseLink"), TEXT("Bip001-R-Foot") } };
	for (int32 S = 0; S < 2; S++)
		for (int32 I = 0; I < 4; I++) R.Leg[S][I] = F(Legs[S][I]);
	const TCHAR* Links[NumChain] = { TEXT("B_Weapon01"), TEXT("B_Weapon02"), TEXT("B_Weapon03"), TEXT("B_Weapon04"), TEXT("B_Weapon05"), TEXT("B_Weapon05_end") };
	R.bValid = R.Spine[0] != INDEX_NONE && R.Spine[1] != INDEX_NONE && R.Neck != INDEX_NONE && R.Head != INDEX_NONE
		&& R.UpperArm != INDEX_NONE && R.Forearm != INDEX_NONE && R.Hand != INDEX_NONE && R.Haft != INDEX_NONE;
	for (int32 I = 0; I < NumChain; I++)
	{
		R.Chain[I] = F(Links[I]);
		R.bValid &= R.Chain[I] != INDEX_NONE;
	}
	if (!R.bValid) return R;
	// A link's length: how far its child sits from it in the reference pose (the bones carry no scale).
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	for (int32 I = 0; I + 1 < NumChain; I++) R.LinkLength[I] = (float)Local[R.Chain[I + 1]].GetTranslation().Size();
	return R;
}

// ----- Game thread -----

void UEFPBossAnimInstance::Setup(UAnimSequence* InLoop, UAnimSequence* InDeath)
{
	Loop = InLoop;
	Death = InDeath;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	Rig = FEFPBossRig::Find(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr);
}

void UEFPBossAnimInstance::SetGuard(float Weight, const FVector& Grip, const FVector& ClubDir, const FVector& ElbowHint, const FVector* Chain, float HaftScale)
{
	Input.HaftScale = FMath::Max(0.1f, HaftScale);
	Input.Guard = FMath::Clamp(Weight, 0.f, 1.f);
	Input.Grip = Grip;
	Input.ClubDir = ClubDir.GetSafeNormal();
	Input.ElbowHint = ElbowHint;
	if (Chain)
		for (int32 I = 0; I < FEFPBossRig::NumChain; I++) Input.Chain[I] = Chain[I];
}

void UEFPBossAnimInstance::PlayDeath(float BlendTime)
{
	if (Input.DeathTime >= 0.f) return;
	Input.DeathTime = 0.f;
	Input.DeathBlend = 0.f;
	DeathBlendTime = FMath::Max(0.01f, BlendTime);
}

void UEFPBossAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (Loop && Loop->GetPlayLength() > KINDA_SMALL_NUMBER) Input.LoopTime = FMath::Fmod(Input.LoopTime + DeltaSeconds, Loop->GetPlayLength());
	if (Input.DeathTime >= 0.f)
	{
		Input.DeathTime += DeltaSeconds;
		Input.DeathBlend = FMath::Clamp(Input.DeathTime / DeathBlendTime, 0.f, 1.f);
	}
}

FAnimInstanceProxy* UEFPBossAnimInstance::CreateAnimInstanceProxy()
{
	return new FEFPBossAnimProxy(this);
}

void UEFPBossAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FEFPBossAnimProxy*>(InProxy);
}

// ----- Worker thread -----

void FEFPBossAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UEFPBossAnimInstance* I = CastChecked<UEFPBossAnimInstance>(InAnimInstance);
	Loop = I->Loop;
	Death = I->Death;
	Rig = I->Rig;
	In = I->Input;
}

bool FEFPBossAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Loop)
	{
		FAnimationPoseData Data = { Output.Pose, Output.Curve, Output.CustomAttributes };
		Loop->GetAnimationPose(Data, FAnimExtractContext((double)In.LoopTime, false, {}, true));
	}
	else
	{
		Output.ResetToRefPose();
	}
	if (Rig.bValid && (In.Flinch > 1e-3f || In.Guard > 1e-3f || In.Fluster > 1e-3f || In.Pain > 1e-3f || In.Rear > 1e-3f || In.Fall > 1e-3f
		|| In.bHornOff[0] || In.bHornOff[1])) ApplyLayers(Output.Pose);
	// Going down: the death clip over all of it (held on its last frame).
	if (Death && In.DeathTime >= 0.f && In.DeathBlend > 1e-3f)
	{
		FCompactPose Dying;
		Dying.SetBoneContainer(&Output.Pose.GetBoneContainer());
		FBlendedCurve Curve;
		Curve.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData Data(Dying, Curve, Attributes);
		Death->GetAnimationPose(Data, FAnimExtractContext((double)FMath::Min(In.DeathTime, Death->GetPlayLength()), false, {}, false));
		for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex()) Output.Pose[I].BlendWith(Dying[I], In.DeathBlend);
	}
	Output.Pose.NormalizeRotations();
	return true;
}

void FEFPBossAnimProxy::ApplyBodyReactions(FCompactPose& Pose, FTransform OutFeet[2][2]) const
{
	// These move the whole body, so they are written into the bones' own (parent-relative) transforms: what hangs off a
	// bone goes with it. (The layers after this one set bones where they should be in the mesh's space, one by one.)
	const FBoneContainer& BC = Pose.GetBoneContainer();
	auto C = [&BC](int32 MeshIndex)
	{
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	auto Ok = [](FCompactPoseBoneIndex I) { return I.GetInt() != INDEX_NONE; };
	FCSPose<FCompactPose> CS;
	CS.InitPose(Pose);
	// Where the hooves are before any of it: they stay there (the legs are bent to them afterwards).
	for (int32 S = 0; S < 2; S++)
		for (int32 I = 0; I < 2; I++)
			if (const FCompactPoseBoneIndex B = C(Rig.Leg[S][2 + I]); Ok(B)) OutFeet[S][I] = FTransform(CS.GetComponentSpaceTransform(B));
	// A bone given a new place in the mesh's space, as it was posed: written relative to its parent as that was posed.
	auto Place = [&](FCompactPoseBoneIndex I, const FVector& Move, const FQuat& Turn)
	{
		if (!Ok(I)) return;
		FTransform T(CS.GetComponentSpaceTransform(I));
		T.SetRotation((Turn * T.GetRotation()).GetNormalized());
		T.AddToTranslation(Move);
		const FCompactPoseBoneIndex Parent = BC.GetParentBoneIndex(I);
		Pose[I] = Ok(Parent) ? T.GetRelativeTransform(FTransform(CS.GetComponentSpaceTransform(Parent))) : T;
	};
	const FVector Up = FVector::UpVector, Fwd(0.0, 1.0, 0.0), Left(1.0, 0.0, 0.0);
	auto Lean = [&Up](const FVector& Toward, float Deg)
	{
		const float A = FMath::DegreesToRadians(Deg);
		return FQuat::FindBetweenNormals(Up, (Up * FMath::Cos(A) + Toward * FMath::Sin(A)).GetSafeNormal());
	};
	const float P = In.Pain, F = In.Fluster, T = In.FlusterTime;
	// Without its weapon: down on a knee a little, bent over the hurt hand (its right).
	// Without its head: it cannot see - it casts about from side to side, unsteady on its feet.
	// Dying: it rears up and back, then folds forward and down onto its knees, a heap.
	const float Rear = In.Rear, Fall = In.Fall;
	const FVector Sink = Up * (-38.f * P + 14.f * Rear - 115.f * Fall) + Fwd * (-25.f * Rear + 30.f * Fall) + Left * (F * 9.f * FMath::Sin(T * 3.1f));
	Place(C(Rig.Hips), Sink, FQuat::Identity);
	const float Yaw = FMath::DegreesToRadians(F * 22.f * FMath::Sin(T * 3.4f));
	const float Yaw2 = FMath::DegreesToRadians(F * 14.f * FMath::Sin(T * 3.4f + 0.7f));
	Place(C(Rig.Spine[0]), FVector::ZeroVector, FQuat(Up, Yaw) * Lean(Fwd, 13.f * P + F * 4.f * FMath::Sin(T * 5.3f) - 16.f * Rear + 42.f * Fall) * Lean(-Left, 5.f * P + 6.f * Fall));
	Place(C(Rig.Spine[1]), FVector::ZeroVector, FQuat(Up, Yaw2) * Lean(Fwd, 9.f * P - 10.f * Rear + 26.f * Fall));
}

void FEFPBossAnimProxy::ApplyLayers(FCompactPose& Pose) const
{
	const FBoneContainer& BC = Pose.GetBoneContainer();
	auto C = [&BC](int32 MeshIndex)
	{
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	auto Ok = [](FCompactPoseBoneIndex I) { return I.GetInt() != INDEX_NONE; };
	const bool bReact = In.Fluster > 1e-3f || In.Pain > 1e-3f || In.Rear > 1e-3f || In.Fall > 1e-3f;
	FTransform Feet[2][2];
	if (bReact) ApplyBodyReactions(Pose, Feet);
	FCSPose<FCompactPose> CS;
	CS.InitPose(Pose);
	auto Get = [&CS](FCompactPoseBoneIndex I) { return FTransform(CS.GetComponentSpaceTransform(I)); };
	auto Set = [&CS](FCompactPoseBoneIndex I, const FTransform& T)
	{
		const FBoneTransform B(I, T);
		CS.SafeSetCSBoneTransforms(MakeArrayView(&B, 1));
	};
	auto Turn = [&](FCompactPoseBoneIndex I, const FQuat& Q)
	{
		if (!Ok(I)) return;
		FTransform T = Get(I);
		T.SetRotation((Q * T.GetRotation()).GetNormalized());
		Set(I, T);
	};
	const FVector Up = FVector::UpVector;

	// ---- The flinch: the head snapped back along the blow, the neck and the back after it ----
	if (In.Flinch > 1e-3f && !In.FlinchDir.IsNearlyZero())
	{
		const FVector D = FVector(In.FlinchDir.X, In.FlinchDir.Y, 0.f).GetSafeNormal();
		auto Tip = [&Up, &D](float Deg)
		{
			const float A = FMath::DegreesToRadians(Deg);
			return FQuat::FindBetweenNormals(Up, (Up * FMath::Cos(A) + D * FMath::Sin(A)).GetSafeNormal());
		};
		const float K = In.Flinch;
		Turn(C(Rig.Spine[0]), Tip(6.f * K));
		Turn(C(Rig.Spine[1]), Tip(9.f * K));
		Turn(C(Rig.Neck), Tip(16.f * K));
		Turn(C(Rig.Head), Tip(20.f * K));
	}

	// ---- The club guard ----
	const float G = In.Guard;
	const FCompactPoseBoneIndex UpperArm = C(Rig.UpperArm), Forearm = C(Rig.Forearm), Hand = C(Rig.Hand), Haft = C(Rig.Haft);
	FCompactPoseBoneIndex Chain[FEFPBossRig::NumChain];
	for (int32 I = 0; I < FEFPBossRig::NumChain; I++) Chain[I] = C(Rig.Chain[I]);
	bool bChain = true;
	for (const FCompactPoseBoneIndex I : Chain) bChain &= Ok(I);
	if (G > 1e-3f && Ok(UpperArm) && Ok(Forearm) && Ok(Hand) && Ok(Haft) && bChain)
	{
		// The haft as the clip holds it: its butt, the way it points, where along it the hand is and how far off.
		const FTransform TH = Get(Hand);
		const FVector Butt = Get(Haft).GetLocation();
		const FVector A = (Get(Chain[0]).GetLocation() - Butt).GetSafeNormal();
		const FVector GripNow = Butt + A * ((TH.GetLocation() - Butt) | A);
		const FVector Off = TH.GetLocation() - GripNow;
		// Turned so the haft points the guard's way, the grip where the guard holds it.
		const FQuat Q = FQuat::FindBetweenNormals(A, In.ClubDir);
		const FVector HandAt = FMath::Lerp(TH.GetLocation(), In.Grip + Q.RotateVector(Off), G);
		const FQuat HandRot = FQuat::Slerp(TH.GetRotation(), (Q * TH.GetRotation()).GetNormalized(), G);
		FTransform TA = Get(UpperArm), TB = Get(Forearm), TE = TH;
		const FVector Natural = TB.GetLocation() + (TB.GetLocation() - (TA.GetLocation() + TE.GetLocation()) * 0.5f);
		AnimationCore::SolveTwoBoneIK(TA, TB, TE, FMath::Lerp(Natural, In.ElbowHint, G), HandAt, false, 1.0, 1.0);
		TE.SetRotation(HandRot);
		const FBoneTransform Arm[3] = { FBoneTransform(UpperArm, TA), FBoneTransform(Forearm, TB), FBoneTransform(Hand, TE) };
		CS.SafeSetCSBoneTransforms(MakeArrayView(Arm, 3));
		// The haft longer, about the grip (the hand stays on it): its bone scaled along its length and moved back so the
		// grip stays put; the chain's first link back to its own size (the rest hang off it).
		const float S = FMath::Lerp(1.f, In.HaftScale, G);
		if (FMath::Abs(S - 1.f) > 1e-3f)
		{
			FTransform TF = Get(Haft);
			const FVector Butt2 = TF.GetLocation();
			const FVector A2 = (Get(Chain[0]).GetLocation() - Butt2).GetSafeNormal();
			const double Along = (Get(Hand).GetLocation() - Butt2) | A2;
			TF.SetLocation(Butt2 - A2 * (Along * (S - 1.f)));
			// Its length in its own frame: the way to the chain's first link, from the reference pose.
			const FVector L = TF.GetRotation().UnrotateVector(A2).GetAbs();
			TF.SetScale3D(TF.GetScale3D() * (FVector::OneVector + L * (S - 1.f)));
			Set(Haft, TF);
			FTransform T0 = Get(Chain[0]);
			T0.SetScale3D(FVector::OneVector);
			Set(Chain[0], T0);
		}
		// The chain hangs where the rope hangs: each link turned to the way to the next.
		for (int32 I = 0; I + 1 < FEFPBossRig::NumChain; I++)
		{
			const FVector From = Get(Chain[I]).GetLocation(), To = Get(Chain[I + 1]).GetLocation();
			const FVector Want = (In.Chain[I + 1] - In.Chain[I]).GetSafeNormal();
			const FVector Have = (To - From).GetSafeNormal();
			if (Want.IsNearlyZero() || Have.IsNearlyZero()) continue;
			Turn(Chain[I], FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Have, Want), G));
		}
	}

	// ---- What losing a part does to its limbs ----
	if (bReact)
	{
		const FVector Fwd(0.0, 1.0, 0.0), Left(1.0, 0.0, 0.0);
		// The hips have sunk or swayed: each leg bent so its hoof stays where it stood (thigh and calf to the hock's
		// link, the link and the hoof put back).
		for (int32 S = 0; S < 2; S++)
		{
			const FCompactPoseBoneIndex Thigh = C(Rig.Leg[S][0]), Calf = C(Rig.Leg[S][1]), Link = C(Rig.Leg[S][2]), Foot = C(Rig.Leg[S][3]);
			if (!Ok(Thigh) || !Ok(Calf) || !Ok(Link) || !Ok(Foot)) continue;
			FTransform TA = Get(Thigh), TB = Get(Calf), TE = Get(Link);
			AnimationCore::SolveTwoBoneIK(TA, TB, TE, TB.GetLocation() + Fwd * 120.f, Feet[S][0].GetLocation(), false, 1.0, 1.0);
			const FBoneTransform Leg[4] = { FBoneTransform(Thigh, TA), FBoneTransform(Calf, TB), FBoneTransform(Link, Feet[S][0]), FBoneTransform(Foot, Feet[S][1]) };
			CS.SafeSetCSBoneTransforms(MakeArrayView(Leg, 4));
		}
		// An arm reaching for a spot (the hand keeps its turn).
		auto Reach = [&](FCompactPoseBoneIndex A0, FCompactPoseBoneIndex A1, FCompactPoseBoneIndex A2, const FVector& To, const FVector& Hint, float W)
		{
			if (W <= 1e-3f || !Ok(A0) || !Ok(A1) || !Ok(A2)) return;
			FTransform TA = Get(A0), TB = Get(A1), TE = Get(A2);
			const FQuat HandRot = TE.GetRotation();
			const FVector Natural = TB.GetLocation() + (TB.GetLocation() - (TA.GetLocation() + TE.GetLocation()) * 0.5f);
			AnimationCore::SolveTwoBoneIK(TA, TB, TE, FMath::Lerp(Natural, Hint, W), FMath::Lerp(TE.GetLocation(), To, W), false, 1.0, 1.0);
			TE.SetRotation(HandRot);
			const FBoneTransform Arm[3] = { FBoneTransform(A0, TA), FBoneTransform(A1, TB), FBoneTransform(A2, TE) };
			CS.SafeSetCSBoneTransforms(MakeArrayView(Arm, 3));
		};
		const FCompactPoseBoneIndex L0 = C(Rig.LeftArm[0]), L1 = C(Rig.LeftArm[1]), L2 = C(Rig.LeftArm[2]);
		// Without its head: the left hand gropes where it was, up and down - the right too once it holds no weapon.
		const float Grope = In.Fluster * (1.f - In.Pain);
		const float Pat = 14.f * FMath::Sin(In.FlusterTime * 7.f);
		Reach(L0, L1, L2, In.HeadAt + Left * 20.f + FVector(0.0, 0.0, Pat - 6.0), In.HeadAt + FVector(80.0, -20.0, -50.0), Grope);
		Reach(UpperArm, Forearm, Hand, In.HeadAt - Left * 20.f + FVector(0.0, 0.0, -Pat - 6.0), In.HeadAt + FVector(-80.0, -20.0, -50.0), Grope * (1.f - G));
		// Without its weapon: the hand that held it drawn in before the chest, shaking, the other clasped over it.
		if (const FCompactPoseBoneIndex Chest = C(Rig.Spine[1]); In.Pain > 1e-3f && Ok(Chest))
		{
			const FVector Shake(2.5f * FMath::Sin(In.PainTime * 31.f), 0.0, 2.f * FMath::Sin(In.PainTime * 23.f));
			const FVector At = Get(Chest).GetLocation() + FVector(-14.0, 60.0, -8.0) + Shake * In.Pain;
			Reach(UpperArm, Forearm, Hand, At, At + FVector(-70.0, -30.0, -35.0), In.Pain);
			Reach(L0, L1, L2, At + FVector(15.0, 3.0, 4.0), At + FVector(70.0, -30.0, -35.0), In.Pain);
		}
	}

	// ---- Dying: the arms drop to the ground before it; the horns that have come off lie where they fell ----
	if (In.Fall > 1e-3f)
	{
		if (const FCompactPoseBoneIndex Hips = C(Rig.Hips); Ok(Hips))
		{
			const FVector At = Get(Hips).GetLocation();
			auto Drop = [&](FCompactPoseBoneIndex A0, FCompactPoseBoneIndex A1, FCompactPoseBoneIndex A2, float Side)
			{
				if (!Ok(A0) || !Ok(A1) || !Ok(A2)) return;
				FTransform TA = Get(A0), TB = Get(A1), TE = Get(A2);
				const FQuat HandRot = TE.GetRotation();
				const FVector To(At.X + Side * 75.0, At.Y + 125.0, 22.0);
				AnimationCore::SolveTwoBoneIK(TA, TB, TE, To + FVector(Side * 60.0, -90.0, 60.0), FMath::Lerp(TE.GetLocation(), To, In.Fall), false, 1.0, 1.0);
				TE.SetRotation(HandRot);
				const FBoneTransform Arm[3] = { FBoneTransform(A0, TA), FBoneTransform(A1, TB), FBoneTransform(A2, TE) };
				CS.SafeSetCSBoneTransforms(MakeArrayView(Arm, 3));
			};
			Drop(C(Rig.LeftArm[0]), C(Rig.LeftArm[1]), C(Rig.LeftArm[2]), 1.f);
			Drop(UpperArm, Forearm, Hand, -1.f);
		}
	}
	for (int32 S = 0; S < 2; S++)
		if (const FCompactPoseBoneIndex Horn = C(Rig.Horn[S]); In.bHornOff[S] && Ok(Horn))
		{
			FTransform TH = Get(Horn);
			TH.SetLocation(In.HornLoc[S]);
			TH.SetRotation(In.HornRot[S]);
			Set(Horn, TH);
		}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Pose);
}
