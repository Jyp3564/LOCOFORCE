#include "Player/EFPTrooperAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "AnimationRuntime.h"

// ----- Game thread -----

void UEFPTrooperAnimInstance::Play(UAnimSequence* Anim, bool bLoop, float BlendTime, float Rate, bool bTogether, bool bRestart)
{
	if (!Anim) return;
	const float Speed = BlendTime > KINDA_SMALL_NUMBER ? 1.f / BlendTime : 1000.f;
	if (!bTogether)
	{
		for (FEFPAnimLayer& L : Layers)
		{
			if (L.Anim == Anim) continue;
			L.Target = 0.f;
			L.FadeSpeed = Speed;
		}
	}
	FEFPAnimLayer* Layer = Find(Anim);
	if (!Layer)
	{
		Layer = &Layers.AddDefaulted_GetRef();
		Layer->Anim = Anim;
		Layer->Weight = Layers.Num() == 1 ? 1.f : 0.f; // the very first clip shows at once
	}
	else if (bRestart || (!Layer->bLoop && Layer->Target <= 0.f))
	{
		Layer->Time = 0.f; // a one-shot that was fading out starts over
	}
	Layer->bLoop = bLoop;
	Layer->Rate = Rate;
	Layer->Target = 1.f;
	Layer->FadeSpeed = Speed;
	Layer->Share = 1.f;
}

void UEFPTrooperAnimInstance::SetShare(const UAnimSequence* Anim, float Share)
{
	if (FEFPAnimLayer* L = Find(Anim)) L->Share = FMath::Max(0.f, Share);
}

void UEFPTrooperAnimInstance::SetRate(const UAnimSequence* Anim, float Rate)
{
	if (FEFPAnimLayer* L = Find(Anim)) L->Rate = Rate;
}

void UEFPTrooperAnimInstance::SetTime(const UAnimSequence* Anim, float Time)
{
	if (FEFPAnimLayer* L = Find(Anim)) L->Time = FMath::Clamp(Time, 0.f, L->Anim ? L->Anim->GetPlayLength() : Time);
}

bool UEFPTrooperAnimInstance::HasFinished(const UAnimSequence* Anim) const
{
	const FEFPAnimLayer* L = Find(Anim);
	return L && L->Target > 0.f && !L->bLoop && L->Time >= L->Anim->GetPlayLength() - KINDA_SMALL_NUMBER;
}

bool UEFPTrooperAnimInstance::IsPlaying(const UAnimSequence* Anim) const
{
	const FEFPAnimLayer* L = Find(Anim);
	return L && L->Target > 0.f;
}

FEFPAnimLayer* UEFPTrooperAnimInstance::Find(const UAnimSequence* Anim)
{
	return Layers.FindByPredicate([Anim](const FEFPAnimLayer& L) { return L.Anim == Anim; });
}

const FEFPAnimLayer* UEFPTrooperAnimInstance::Find(const UAnimSequence* Anim) const
{
	return Layers.FindByPredicate([Anim](const FEFPAnimLayer& L) { return L.Anim == Anim; });
}

void UEFPTrooperAnimInstance::Advance(float DeltaSeconds)
{
	for (FEFPAnimLayer& L : Layers)
	{
		if (!L.Anim) continue;
		const float Length = L.Anim->GetPlayLength();
		L.Time += DeltaSeconds * L.Rate;
		if (L.bLoop && Length > KINDA_SMALL_NUMBER) L.Time = FMath::Fmod(L.Time, Length);
		else L.Time = FMath::Clamp(L.Time, 0.f, Length);
		L.Weight = FMath::FInterpConstantTo(L.Weight, L.Target, DeltaSeconds, L.FadeSpeed);
	}
	Layers.RemoveAll([](const FEFPAnimLayer& L) { return !L.Anim || (L.Target <= 0.f && L.Weight <= 0.f); });
}

void UEFPTrooperAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	Advance(DeltaSeconds);
}

FAnimInstanceProxy* UEFPTrooperAnimInstance::CreateAnimInstanceProxy()
{
	return new FEFPTrooperAnimProxy(this);
}

void UEFPTrooperAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FEFPTrooperAnimProxy*>(InProxy);
}

// ----- Worker thread -----

void FEFPTrooperAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	Samples.Reset();
	const UEFPTrooperAnimInstance* Instance = CastChecked<UEFPTrooperAnimInstance>(InAnimInstance);
	for (const FEFPAnimLayer& L : Instance->Layers)
	{
		const float W = L.Weight * L.Share;
		if (L.Anim && W > KINDA_SMALL_NUMBER) Samples.Add({ L.Anim, L.Time, L.bLoop, W });
	}
	GripAnim = Instance->Grip;
	GripTime = Instance->GripTime;
}

bool FEFPTrooperAnimProxy::Evaluate(FPoseContext& Output)
{
	float Total = 0.f;
	for (const FSample& S : Samples) Total += S.Weight;
	if (Samples.Num() == 0 || Total <= KINDA_SMALL_NUMBER)
	{
		Output.ResetToRefPose();
		return true;
	}

	FAnimationPoseData OutData = { Output.Pose, Output.Curve, Output.CustomAttributes };
	if (Samples.Num() == 1)
	{
		Samples[0].Anim->GetAnimationPose(OutData, FAnimExtractContext(Samples[0].Time, false, {}, Samples[0].bLoop));
	}
	else
	{
		const int32 N = Samples.Num();
		TArray<FCompactPose, TInlineAllocator<4>> Poses;
		TArray<FBlendedCurve, TInlineAllocator<4>> Curves;
		TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<4>> Attributes;
		TArray<float, TInlineAllocator<4>> Weights;
		Poses.AddZeroed(N);
		Curves.AddZeroed(N);
		Attributes.AddZeroed(N);
		Weights.AddZeroed(N);
		for (int32 I = 0; I < N; ++I)
		{
			Poses[I].SetBoneContainer(&Output.Pose.GetBoneContainer());
			Curves[I].InitFrom(Output.Curve);
			FAnimationPoseData Data = { Poses[I], Curves[I], Attributes[I] };
			Samples[I].Anim->GetAnimationPose(Data, FAnimExtractContext(Samples[I].Time, false, {}, Samples[I].bLoop));
			Weights[I] = Samples[I].Weight / Total;
		}
		FAnimationRuntime::BlendPosesTogether(Poses, Curves, Attributes, Weights, OutData);
	}
	// The sword hand's fingers from the grip clip, over whatever the body does.
	if (GripAnim)
	{
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		const int32 HandMesh = Bones.GetReferenceSkeleton().FindBoneIndex(TEXT("hand_r"));
		const FCompactPoseBoneIndex Hand = HandMesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
			: Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HandMesh));
		if (Hand.GetInt() != INDEX_NONE)
		{
			FCompactPose GripPose;
			GripPose.SetBoneContainer(&Bones);
			FBlendedCurve GripCurve;
			GripCurve.InitFrom(Output.Curve);
			UE::Anim::FStackAttributeContainer GripAttributes;
			FAnimationPoseData GripData = { GripPose, GripCurve, GripAttributes };
			GripAnim->GetAnimationPose(GripData, FAnimExtractContext(GripTime, false, {}, false));
			for (const FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
				for (FCompactPoseBoneIndex P = Bones.GetParentBoneIndex(I); P.GetInt() != INDEX_NONE; P = Bones.GetParentBoneIndex(P))
					if (P == Hand)
					{
						Output.Pose[I] = GripPose[I];
						break;
					}
		}
	}
	// The body follows the actor: whatever the clips do with the root (the run's forward travel) is dropped.
	Output.Pose[FCompactPoseBoneIndex(0)] = FTransform::Identity;
	Output.Pose.NormalizeRotations();
	return true;
}
