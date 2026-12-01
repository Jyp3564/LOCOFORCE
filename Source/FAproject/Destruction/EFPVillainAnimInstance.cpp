#include "Destruction/EFPVillainAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "BonePose.h"
#include "TwoBoneIK.h"

// ----- The rig -----

namespace
{
	int32 FindBone(const FReferenceSkeleton& Ref, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* N : Names)
		{
			const int32 I = Ref.FindBoneIndex(FName(N));
			if (I != INDEX_NONE) return I;
		}
		return INDEX_NONE;
	}
}

FEFPVillainRig FEFPVillainRig::Find(const USkeletalMesh* Mesh, const FVector& ForwardCS)
{
	FEFPVillainRig R;
	if (!Mesh) return R;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	R.Pelvis = FindBone(Ref, { TEXT("Bip001-Pelvis"), TEXT("pelvis") });
	R.Spine[0] = FindBone(Ref, { TEXT("Bip001-Spine"), TEXT("spine_01") });
	R.Spine[1] = FindBone(Ref, { TEXT("Bip001-Spine1"), TEXT("spine_02") });
	R.Spine[2] = FindBone(Ref, { TEXT("Bip001-Spine2"), TEXT("spine_03") });
	R.Neck = FindBone(Ref, { TEXT("Bip001-Neck"), TEXT("neck_01") });
	R.Head = FindBone(Ref, { TEXT("Bip001-Head"), TEXT("head") });
	const TCHAR* Side[2] = { TEXT("L"), TEXT("R") };
	const TCHAR* side[2] = { TEXT("l"), TEXT("r") };
	for (int32 S = 0; S < 2; S++)
	{
		auto Biped = [&](const TCHAR* Part) { return FString::Printf(TEXT("Bip001-%s-%s"), Side[S], Part); };
		auto Ue = [&](const TCHAR* Part) { return FString::Printf(TEXT("%s_%s"), Part, side[S]); };
		auto Get = [&](const TCHAR* BipedPart, const TCHAR* UePart) { return FindBone(Ref, { *Biped(BipedPart), *Ue(UePart) }); };
		R.Clavicle[S] = Get(TEXT("Clavicle"), TEXT("clavicle"));
		R.UpperArm[S] = Get(TEXT("UpperArm"), TEXT("upperarm"));
		R.Forearm[S] = Get(TEXT("Forearm"), TEXT("lowerarm"));
		R.Hand[S] = Get(TEXT("Hand"), TEXT("hand"));
		R.Thigh[S] = Get(TEXT("Thigh"), TEXT("thigh"));
		R.Calf[S] = Get(TEXT("Calf"), TEXT("calf"));
		R.Foot[S] = Get(TEXT("Foot"), TEXT("foot"));
	}
	R.bValid = R.Pelvis != INDEX_NONE && R.Head != INDEX_NONE && R.Neck != INDEX_NONE && R.Spine[0] != INDEX_NONE;
	for (int32 S = 0; S < 2; S++)
		R.bValid &= R.UpperArm[S] != INDEX_NONE && R.Forearm[S] != INDEX_NONE && R.Hand[S] != INDEX_NONE
			&& R.Thigh[S] != INDEX_NONE && R.Calf[S] != INDEX_NONE && R.Foot[S] != INDEX_NONE;
	if (!R.bValid) return R;

	// The reference pose in mesh space: the head's facing in its own frame, and the height.
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> CS;
	CS.SetNum(Local.Num());
	for (int32 I = 0; I < Local.Num(); I++)
	{
		const int32 P = Ref.GetParentIndex(I);
		CS[I] = P >= 0 ? Local[I] * CS[P] : Local[I];
	}
	R.HeadForward = CS[R.Head].GetRotation().UnrotateVector(ForwardCS.GetSafeNormal());
	R.Height = FMath::Max(50.f, (float)CS[R.Head].GetLocation().Z * 1.08f);
	return R;
}

EEFPStruckPart FEFPVillainRig::PartAtHeight(float F) const
{
	if (F > 0.8f) return EEFPStruckPart::Head;
	if (F > 0.6f) return EEFPStruckPart::Chest;
	if (F > 0.44f) return EEFPStruckPart::Hips;
	return EEFPStruckPart::Legs;
}

// ----- Game thread -----

void UEFPVillainAnimInstance::Setup(UAnimSequence* InIdle, const FVector& InForwardCS, float StartTime)
{
	Idle = InIdle;
	IdleTime = StartTime;
	ForwardCS = InForwardCS.GetSafeNormal();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	Rig = FEFPVillainRig::Find(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr, ForwardCS);
}

void UEFPVillainAnimInstance::SetBrace(float Guard, float Look, const FVector& InThreatWorld, bool bOverhead)
{
	if (bBraceFrozen) return;
	Input.Guard = FMath::Clamp(Guard, 0.f, 1.f);
	Input.Look = FMath::Clamp(Look, 0.f, 1.f);
	Input.bOverhead = bOverhead;
	ThreatWorld = InThreatWorld;
	if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
		Input.ThreatCS = Mesh->GetComponentTransform().InverseTransformPosition(ThreatWorld);
}

void UEFPVillainAnimInstance::SetStruck(float Amount, EEFPStruckPart Part, const FVector& HitDirWorld)
{
	Input.Struck = FMath::Clamp(Amount, 0.f, 1.f);
	Input.Part = Part;
	if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
	{
		const FVector D = Mesh->GetComponentTransform().InverseTransformVectorNoScale(HitDirWorld);
		Input.HitDirCS = FVector(D.X, D.Y, 0.f).GetSafeNormal();
	}
	if (Input.HitDirCS.IsNearlyZero()) Input.HitDirCS = -ForwardCS; // (straight down: as if from the front)
}

void UEFPVillainAnimInstance::Advance(float DeltaSeconds)
{
	if (Idle && Idle->GetPlayLength() > KINDA_SMALL_NUMBER) IdleTime = FMath::Fmod(IdleTime + DeltaSeconds, Idle->GetPlayLength());
	Input.Time += DeltaSeconds;
	// The threat moves; while the brace still follows it, so does where the head and arms go.
	if (!bBraceFrozen && Input.Look + Input.Guard > 0.f)
		if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
			Input.ThreatCS = Mesh->GetComponentTransform().InverseTransformPosition(ThreatWorld);
}

void UEFPVillainAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	Advance(DeltaSeconds);
}

FAnimInstanceProxy* UEFPVillainAnimInstance::CreateAnimInstanceProxy()
{
	return new FEFPVillainAnimProxy(this);
}

void UEFPVillainAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FEFPVillainAnimProxy*>(InProxy);
}

// ----- Worker thread -----

void FEFPVillainAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UEFPVillainAnimInstance* I = CastChecked<UEFPVillainAnimInstance>(InAnimInstance);
	Idle = I->Idle;
	IdleTime = I->IdleTime;
	Rig = I->Rig;
	Forward = I->ForwardCS;
	In = I->Input;
}

bool FEFPVillainAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Idle)
	{
		FAnimationPoseData Data = { Output.Pose, Output.Curve, Output.CustomAttributes };
		Idle->GetAnimationPose(Data, FAnimExtractContext((double)IdleTime, false, {}, true));
	}
	else
	{
		Output.ResetToRefPose();
	}
	if (Rig.bValid && (In.Guard > 1e-3f || In.Look > 1e-3f || In.Struck > 1e-3f)) ApplyLayers(Output.Pose);
	Output.Pose.NormalizeRotations();
	return true;
}

void FEFPVillainAnimProxy::ApplyLayers(FCompactPose& Pose) const
{
	const FBoneContainer& BC = Pose.GetBoneContainer();
	auto C = [&BC](int32 MeshIndex)
	{
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	auto Ok = [](FCompactPoseBoneIndex I) { return I.GetInt() != INDEX_NONE; };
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
	const FVector F = Forward;
	const FVector R = FVector::CrossProduct(Up, F).GetSafeNormal(); // the body's right
	const float H = Rig.Height;
	// Tips a bone's top toward Toward (horizontal) by Deg (negative: away), about the bone itself.
	auto Tip = [&Up](const FVector& Toward, float Deg)
	{
		const float A = FMath::DegreesToRadians(Deg);
		return FQuat::FindBetweenNormals(Up, (Up * FMath::Cos(A) + Toward * FMath::Sin(A)).GetSafeNormal());
	};
	auto Solve = [&](FCompactPoseBoneIndex A, FCompactPoseBoneIndex B, FCompactPoseBoneIndex E, const FVector& Effector,
		const FVector& JointTarget, const FQuat* EndRot)
	{
		if (!Ok(A) || !Ok(B) || !Ok(E)) return;
		FTransform TA = Get(A), TB = Get(B), TE = Get(E);
		const FQuat EndRel = TB.GetRotation().Inverse() * TE.GetRotation();
		AnimationCore::SolveTwoBoneIK(TA, TB, TE, JointTarget, Effector, false, 1.0, 1.0);
		TE.SetRotation(EndRot ? *EndRot : (TB.GetRotation() * EndRel).GetNormalized());
		const FBoneTransform Chain[3] = { FBoneTransform(A, TA), FBoneTransform(B, TB), FBoneTransform(E, TE) };
		CS.SafeSetCSBoneTransforms(MakeArrayView(Chain, 3));
	};

	const FCompactPoseBoneIndex Pelvis = C(Rig.Pelvis), Neck = C(Rig.Neck), Head = C(Rig.Head);
	FCompactPoseBoneIndex Spine[3], Clav[2], UpperArm[2], Forearm[2], Hand[2], Thigh[2], Calf[2], Foot[2];
	for (int32 I = 0; I < 3; I++) Spine[I] = C(Rig.Spine[I]);
	for (int32 S = 0; S < 2; S++)
	{
		Clav[S] = C(Rig.Clavicle[S]); UpperArm[S] = C(Rig.UpperArm[S]); Forearm[S] = C(Rig.Forearm[S]); Hand[S] = C(Rig.Hand[S]);
		Thigh[S] = C(Rig.Thigh[S]); Calf[S] = C(Rig.Calf[S]); Foot[S] = C(Rig.Foot[S]);
	}
	if (!Ok(Pelvis) || !Ok(Head) || !Ok(Neck)) return;
	const float SpineShare[3] = { 0.3f, 0.35f, 0.35f };

	// ---- The brace ----
	const float G = In.Guard, L = In.Look;
	if (G > 1e-3f || L > 1e-3f)
	{
		const FVector H0 = Get(Head).GetLocation();
		FVector D = (In.ThreatCS - H0).GetSafeNormal();
		if (D.IsNearlyZero()) D = F;
		FVector Dh = FVector(D.X, D.Y, 0.f).GetSafeNormal();
		if (Dh.IsNearlyZero()) Dh = F;
		const bool bOver = In.bOverhead;

		// Where the feet stand and the legs hang now: they stay planted.
		FTransform Foot0[2], Thigh0[2];
		for (int32 S = 0; S < 2; S++) { Foot0[S] = Ok(Foot[S]) ? Get(Foot[S]) : FTransform::Identity; Thigh0[S] = Ok(Thigh[S]) ? Get(Thigh[S]) : FTransform::Identity; }
		const float LegLen = Ok(Calf[0]) && Ok(Foot[0])
			? (float)((Thigh0[0].GetLocation() - Get(Calf[0]).GetLocation()).Size() + (Get(Calf[0]).GetLocation() - Foot0[0].GetLocation()).Size())
			: 0.5f * H;

		// 1. It ducks (more under something falling) and draws away from it.
		const FVector Drop = -Up * (G * LegLen * (bOver ? 0.17f : 0.07f)) - Dh * (G * H * (bOver ? 0.012f : 0.035f));
		{
			FTransform P = Get(Pelvis);
			P.AddToTranslation(Drop);
			Set(Pelvis, P);
		}
		// 2. The back: hunched under something falling (bowed forward, a little away from it); bent back from something
		// coming at it.
		const FQuat Bend = bOver ? (Tip(F, 22.f * G) * Tip(-Dh, 5.f * G)) : Tip(-Dh, 15.f * G);
		for (int32 I = 0; I < 3; I++) Turn(Spine[I], FQuat::Slerp(FQuat::Identity, Bend, SpineShare[I]));
		// 3. The legs as they stood (on a Biped the thighs hang off the spine), the feet where they were: the knees bend.
		for (int32 S = 0; S < 2; S++)
		{
			if (!Ok(Thigh[S]) || !Ok(Foot[S])) continue;
			FTransform T = Thigh0[S];
			T.AddToTranslation(Drop);
			Set(Thigh[S], T);
			const FQuat FootRot = Foot0[S].GetRotation();
			Solve(Thigh[S], Calf[S], Foot[S], Foot0[S].GetLocation(), Get(Calf[S]).GetLocation() + F * (0.3f * H), &FootRot);
		}
		// 4. The shoulders come up.
		for (int32 S = 0; S < 2; S++)
		{
			if (!Ok(Clav[S]) || !Ok(UpperArm[S])) continue;
			const FVector Dir = (Get(UpperArm[S]).GetLocation() - Get(Clav[S]).GetLocation()).GetSafeNormal();
			Turn(Clav[S], FQuat::FindBetweenNormals(Dir, (Dir + Up * (0.4f * G)).GetSafeNormal()));
		}
		// 5. Eyes on it: the neck takes a share of the turn, the head the rest (at most 80° all told).
		if (L > 1e-3f)
		{
			const FTransform TH = Get(Head);
			const FVector Fh = TH.GetRotation().RotateVector(Rig.HeadForward);
			const FVector To = (In.ThreatCS - TH.GetLocation()).GetSafeNormal();
			if (!To.IsNearlyZero())
			{
				const float Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)(Fh | To), -1.f, 1.f)));
				FQuat Total = FQuat::FindBetweenNormals(Fh, To);
				if (Ang > 80.f) Total = FQuat::Slerp(FQuat::Identity, Total, 80.f / Ang);
				const FVector Aim = Total.RotateVector(Fh);
				Turn(Neck, FQuat::Slerp(FQuat::Identity, Total, 0.45f * L));
				const FTransform TH2 = Get(Head);
				const FVector Fh2 = TH2.GetRotation().RotateVector(Rig.HeadForward);
				Turn(Head, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Fh2, FMath::Lerp(Fh2, Aim, L).GetSafeNormal()), 1.f));
			}
		}
		// 6. The arms between it and the face: forearms across over the head (elbows out) against something falling; a
		// guard just before the face (elbows down) against something coming at it. A little tremble: straining.
		if (G > 1e-3f)
		{
			const FVector HeadNow = Get(Head).GetLocation();
			for (int32 S = 0; S < 2; S++)
			{
				if (!Ok(UpperArm[S]) || !Ok(Forearm[S]) || !Ok(Hand[S])) continue;
				const float Sg = S == 1 ? 1.f : -1.f;
				const FVector Sh = Get(UpperArm[S]).GetLocation(), El = Get(Forearm[S]).GetLocation(), Ha = Get(Hand[S]).GetLocation();
				FVector Want, Pole;
				if (bOver)
				{
					Want = HeadNow + Up * (0.13f * H) + Dh * (0.05f * H) + R * (Sg * 0.07f * H);
					Pole = Sh + R * (Sg * 0.28f * H) + F * (0.12f * H);
				}
				else
				{
					Want = HeadNow + D * (0.16f * H) + Up * (0.01f * H) + R * (Sg * 0.04f * H);
					Pole = Sh + R * (Sg * 0.12f * H) + F * (0.08f * H) - Up * (0.3f * H);
				}
				const float Ph = In.Time * UE_TWO_PI;
				Want += (R * FMath::Sin(Ph * 7.3f + S * 1.7f) + Up * FMath::Sin(Ph * 6.1f + S)) * (0.004f * H * G);
				const FVector Natural = El + (El - (Sh + Ha) * 0.5f);
				Solve(UpperArm[S], Forearm[S], Hand[S], FMath::Lerp(Ha, Want, G), FMath::Lerp(Natural, Pole, G), nullptr);
			}
		}
	}

	// ---- The struck pose: the part that was hit is thrown far back along the hit, the rest trails ----
	const float K = In.Struck;
	if (K > 1e-3f && In.Part != EEFPStruckPart::None)
	{
		const FVector Hd = In.HitDirCS.IsNearlyZero() ? -F : In.HitDirCS;
		FTransform Thigh0[2];
		for (int32 S = 0; S < 2; S++) Thigh0[S] = Ok(Thigh[S]) ? Get(Thigh[S]) : FTransform::Identity;
		auto Bow = [&](float Deg) { for (int32 I = 0; I < 3; I++) Turn(Spine[I], Tip(Hd, Deg * K * SpineShare[I])); };
		auto KeepLegs = [&] { for (int32 S = 0; S < 2; S++) if (Ok(Thigh[S])) Set(Thigh[S], Thigh0[S]); };
		auto Legs = [&](float Deg) { for (int32 S = 0; S < 2; S++) Turn(Thigh[S], Tip(Hd, Deg * K)); };
		auto Arms = [&](float Deg) { for (int32 S = 0; S < 2; S++) Turn(UpperArm[S], Tip(Hd, Deg * K)); };
		switch (In.Part)
		{
		case EEFPStruckPart::Head: // the head snaps back on the neck
			Bow(14.f); KeepLegs();
			Turn(Neck, Tip(Hd, 30.f * K));
			Turn(Head, Tip(Hd, 34.f * K));
			Arms(28.f);
			break;
		case EEFPStruckPart::Chest: // the chest caves back, head and arms flung after it
			Bow(55.f); KeepLegs();
			Turn(Neck, Tip(Hd, 14.f * K));
			Turn(Head, Tip(Hd, 16.f * K));
			Arms(55.f);
			Legs(14.f);
			break;
		case EEFPStruckPart::Hips: // driven back at the waist: it folds over the blow
			Bow(-34.f); KeepLegs();
			Turn(Neck, Tip(Hd, -10.f * K));
			Arms(-30.f);
			Legs(24.f);
			break;
		case EEFPStruckPart::Legs: // swept off its feet: legs out along the blow, the body falls back over them
			Bow(-18.f); KeepLegs();
			Legs(-48.f);
			Arms(-35.f);
			break;
		default: break;
		}
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Pose);
}
