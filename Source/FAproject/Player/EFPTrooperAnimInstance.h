// The trooper's animation without an Animation Blueprint: a few clips playing at once, each fading in or out, mixed
// by weight. The player tells it what to play per state (EFPPlayer::UpdateModel); the clips are the 3D Platformer
// bundle's retargeted onto the Tester and the kick made for it (Tools/Anim).

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "EFPTrooperAnimInstance.generated.h"

class UAnimSequence;

USTRUCT()
struct FEFPAnimLayer
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Anim;

	float Time = 0.f;
	float Rate = 1.f;
	bool bLoop = true;
	/** Fade weight, moving to Target at FadeSpeed per second. */
	float Weight = 0.f;
	float Target = 1.f;
	float FadeSpeed = 10.f;
	/** Share within the clips playing together (glide: forward / dive / flare). */
	float Share = 1.f;
};

/** What the worker thread evaluates: a copy of the layers taken each update. */
struct FEFPTrooperAnimProxy : public FAnimInstanceProxy
{
	FEFPTrooperAnimProxy() = default;
	explicit FEFPTrooperAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	struct FSample
	{
		const UAnimSequence* Anim = nullptr;
		float Time = 0.f;
		bool bLoop = true;
		float Weight = 0.f;
	};
	TArray<FSample> Samples;
	const UAnimSequence* GripAnim = nullptr;
	float GripTime = 0.f;
};

UCLASS(Transient, NotBlueprintable)
class FAPROJECT_API UEFPTrooperAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/**
	 * Fades Anim in over BlendTime. Unless bTogether, everything else fades out over the same time. Playing a clip
	 * already playing keeps its time unless bRestart.
	 */
	void Play(UAnimSequence* Anim, bool bLoop, float BlendTime, float Rate = 1.f, bool bTogether = false, bool bRestart = false);
	void SetShare(const UAnimSequence* Anim, float Share);
	void SetRate(const UAnimSequence* Anim, float Rate);
	/** Moves a playing clip to Time (s): a swing started at its strike rather than its wind-up. */
	void SetTime(const UAnimSequence* Anim, float Time);
	/**
	 * The right hand's fingers (everything under hand_r) taken from GripAnim at Time over whatever plays (nullptr:
	 * off): the fist round the sword's grip, kept through clips whose hand is open (the glide's flat hand).
	 */
	void SetGrip(UAnimSequence* GripAnim, float Time = 0.f) { Grip = GripAnim; GripTime = Time; }
	/** True when Anim is the clip being faded in and (not looping) has reached its end. */
	bool HasFinished(const UAnimSequence* Anim) const;
	bool IsPlaying(const UAnimSequence* Anim) const;
	/** Advances the clips now (tests and the first frame; normally the mesh does it each tick). */
	void Advance(float DeltaSeconds);

	const TArray<FEFPAnimLayer>& GetLayers() const { return Layers; }

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	FEFPAnimLayer* Find(const UAnimSequence* Anim);
	const FEFPAnimLayer* Find(const UAnimSequence* Anim) const;

	UPROPERTY(Transient)
	TArray<FEFPAnimLayer> Layers;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Grip;
	float GripTime = 0.f;

	friend struct FEFPTrooperAnimProxy;
};
