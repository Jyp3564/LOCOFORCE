// The 강화 NPC's animation without an Animation Blueprint (2026-11-26, the user: "npc가 망치로 깡깡"): her pack's
// idle, and over it the hammering - a strike is her whole upper body, not the arm alone (the user, 2026-12-01:
// "자연스럽게"; before, the straight arm was turned about the shoulder):
//  - the hammer's head is what is animated: cocked up and back over the shoulder, brought down in an arc onto the
//    anvil (the hand leads, the wrist snaps the head through at the end), bounced off it, and up again;
//  - the arm follows by two-bone IK (the elbow bends and opens), the hand turned so the hammer lies along its line;
//  - the spine leans back and turns away on the wind-up, forward and into the blow on the strike.
// Two strikes a 강화; AEFPForge gives the time into them and where the head lands, and times the clank by the same
// FEFPForgeStrikeTimes.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "EFPForgeNpcAnimInstance.generated.h"

class UAnimSequence;

/** A 강화's two strikes in time (s from its start), from FEFPTuning ForgeStrike*. */
struct FAPROJECT_API FEFPForgeStrikeTimes
{
	float Raise = 0.3f;  // the idle -> cocked
	float Fall = 0.11f;  // cocked -> the head on the anvil
	float Bounce = 0.09f; // off it
	float Again = 0.24f; // the bounce -> cocked again
	float Back = 0.35f;  // the last bounce -> the idle

	static FEFPForgeStrikeTimes Get();
	/** When strike N (0 / 1) lands. */
	float HitAt(int32 N) const { return N <= 0 ? Raise + Fall : Raise + Fall + Bounce + Again + Fall; }
	float Total() const { return HitAt(1) + Bounce + Back; }
};

struct FEFPForgeNpcInput
{
	float LoopTime = 0.f;
	/** Seconds into the two strikes; under 0 or past their end: the idle alone. */
	float StrikeTime = -1.f;
	/** Where the hammer's head lands (component space, cm). */
	FVector Target = FVector::ZeroVector;
	/** The hammer's head from the hand's bone, in the bone's own space (cm); zero without a hammer. */
	FVector HeadLocal = FVector::ZeroVector;
	int32 UpperArm = INDEX_NONE;
	int32 LowerArm = INDEX_NONE;
	int32 Hand = INDEX_NONE;
	int32 Spine[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	/** The hammer hand's finger joints (three a finger, index to pinky) and the thumb's last two: closed round the handle. */
	int32 Fingers[12] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	int32 Thumb[2] = { INDEX_NONE, INDEX_NONE };
};

struct FEFPForgeNpcProxy : public FAnimInstanceProxy
{
	FEFPForgeNpcProxy() = default;
	explicit FEFPForgeNpcProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	const UAnimSequence* Loop = nullptr;
	FEFPForgeNpcInput In;
};

UCLASS(Transient, NotBlueprintable)
class FAPROJECT_API UEFPForgeNpcAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void Setup(UAnimSequence* InLoop);
	bool IsSetUp() const { return bSetUp; }
	/** The hammer's head from the hand's bone, in the bone's space (once, when the hammer is put in the hand). */
	void SetHammer(const FVector& HeadLocal) { Input.HeadLocal = HeadLocal; }
	/** This frame: Time s into the two strikes (under 0: none), the head landing at Target (component space). */
	void SetStrike(float Time, const FVector& Target) { Input.StrikeTime = Time; Input.Target = Target; }
	/** The shoulder's bone (mesh index; the game thread reads where it is). */
	int32 GetShoulderBone() const { return Input.UpperArm; }

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	friend struct FEFPForgeNpcProxy;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Loop;
	FEFPForgeNpcInput Input;
	bool bSetUp = false;
};
