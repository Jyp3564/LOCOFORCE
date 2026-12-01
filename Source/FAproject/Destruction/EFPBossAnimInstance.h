// A boss's animation without an Animation Blueprint (2026-11-25, 1-5's Demon Bull): its idle loop, and over it
//  - the club guard: the right arm holds the club (the flail's haft) up before the face where AEFPBoss swings it, the
//    flail's chain hanging off the haft's end as AEFPBoss swings it about (a rope it steps on the game thread);
//  - a flinch: the head snapped back along a blow, the neck and back after it;
//  - the death clip, blended in over the rest and held on its last frame.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "EFPBossAnimInstance.generated.h"

class UAnimSequence;
class USkeletalMesh;

/** The bones the layers move (mesh bone indices), the Demon Bull's Biped names. */
struct FAPROJECT_API FEFPBossRig
{
	int32 Spine[2] = { INDEX_NONE, INDEX_NONE };
	int32 Neck = INDEX_NONE;
	int32 Head = INDEX_NONE;
	int32 UpperArm = INDEX_NONE;
	int32 Forearm = INDEX_NONE;
	int32 Hand = INDEX_NONE;
	/** For what losing a part does to it: the left arm, the hips (Bip001: everything above the ground hangs off it) and
	 *  the legs [left, right] - thigh, calf, the hock's link and the hoof. INDEX_NONE where the model has none. */
	int32 LeftArm[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	int32 Hips = INDEX_NONE;
	/** The great horns on its back [left, right] (Clavicle_L / _R: each a bone of its own, nothing else on it): they come
	 *  off as it dies. */
	int32 Horn[2] = { INDEX_NONE, INDEX_NONE };
	int32 Leg[2][4] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE } };
	/** The haft's butt (B_Weapon_handle); the chain's links B_Weapon01..05 and the mace's end. Chain[0] is the haft's top. */
	int32 Haft = INDEX_NONE;
	static constexpr int32 NumChain = 6;
	int32 Chain[NumChain] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	/** Each link's length (mesh cm): Chain[i] to Chain[i + 1]. */
	float LinkLength[NumChain - 1] = {};
	bool bValid = false;

	static FEFPBossRig Find(const USkeletalMesh* Mesh);
};

/** What the layers need each frame (mesh component space, cm). */
struct FEFPBossPoseInput
{
	float LoopTime = 0.f;
	/** The death clip: time into it (< 0: not dying) and how far it is blended in (0..1). */
	float DeathTime = -1.f;
	float DeathBlend = 0.f;
	/** The flinch (0..1) and the way the blow went. */
	float Flinch = 0.f;
	FVector FlinchDir = FVector::ZeroVector;
	/** The club guard (0..1): where the hand grips the haft, the way the haft points (up from the grip), a hint for the
	 *  elbow, and where the chain's joints hang (Chain[0] at the haft's top). */
	float Guard = 0.f;
	FVector Grip = FVector::ZeroVector;
	FVector ClubDir = FVector::UpVector;
	FVector ElbowHint = FVector::ZeroVector;
	FVector Chain[FEFPBossRig::NumChain];
	/** The haft drawn this many times its length, about the grip (a club that reads at the boss's size). */
	float HaftScale = 1.f;
	/** Its head struck off (0..1, and how long ago): at a loss - it gropes where the head was (HeadAt) and casts about. */
	float Fluster = 0.f;
	float FlusterTime = 0.f;
	FVector HeadAt = FVector::ZeroVector;
	/** Its weapon struck off (0..1, and how long ago): it nurses the hand that held it, down on a knee a little. */
	float Pain = 0.f;
	float PainTime = 0.f;
	/** Dying as the model's own "Dead" does (2026-11-26, the user, after the asset's showcase video): it rears (0..1,
	 *  up and back down), then folds forward onto its knees (Fall 0..1, held), and its back horns come off and drop to the
	 *  ground before it - each where bHornOff says, in mesh space. */
	float Rear = 0.f;
	float Fall = 0.f;
	bool bHornOff[2] = { false, false };
	FVector HornLoc[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FQuat HornRot[2] = { FQuat::Identity, FQuat::Identity };
};

struct FEFPBossAnimProxy : public FAnimInstanceProxy
{
	FEFPBossAnimProxy() = default;
	explicit FEFPBossAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void ApplyLayers(FCompactPose& Pose) const;
	/** What losing a part does to the whole body (the hips sunk, the back bent or cast about), before the limbs' layers. */
	void ApplyBodyReactions(FCompactPose& Pose, FTransform OutFeet[2][2]) const;

	const UAnimSequence* Loop = nullptr;
	const UAnimSequence* Death = nullptr;
	FEFPBossRig Rig;
	FEFPBossPoseInput In;
};

UCLASS(Transient, NotBlueprintable)
class FAPROJECT_API UEFPBossAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void Setup(UAnimSequence* InLoop, UAnimSequence* InDeath);
	/** The guard layer's numbers for this frame (mesh space). */
	void SetGuard(float Weight, const FVector& Grip, const FVector& ClubDir, const FVector& ElbowHint, const FVector* Chain, float HaftScale);
	void SetFlinch(float Amount, const FVector& DirCS) { Input.Flinch = FMath::Clamp(Amount, 0.f, 1.f); Input.FlinchDir = DirCS; }
	/** What losing its head (Fluster) and its weapon (Pain) do to it: each 0..1 and how long since, and where the head's
	 *  middle is (mesh space). */
	void SetReactions(float Fluster, float FlusterTime, float Pain, float PainTime, const FVector& HeadAt)
	{
		Input.Fluster = FMath::Clamp(Fluster, 0.f, 1.f); Input.FlusterTime = FlusterTime;
		Input.Pain = FMath::Clamp(Pain, 0.f, 1.f); Input.PainTime = PainTime; Input.HeadAt = HeadAt;
	}
	/** Dying: how far it rears and has folded, and a horn that has come off (Side 0 left, 1 right) where it is now. */
	void SetFall(float Rear, float Fall) { Input.Rear = FMath::Clamp(Rear, 0.f, 1.f); Input.Fall = FMath::Clamp(Fall, 0.f, 1.f); }
	void SetHorn(int32 Side, const FVector& Loc, const FQuat& Rot) { Input.bHornOff[Side] = true; Input.HornLoc[Side] = Loc; Input.HornRot[Side] = Rot; }
	/** Goes down: the death clip from its start, blended in over BlendTime. */
	void PlayDeath(float BlendTime);
	bool IsDying() const { return Input.DeathTime >= 0.f; }

	const FEFPBossRig& GetRig() const { return Rig; }
	const FEFPBossPoseInput& GetInput() const { return Input; }

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Loop;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Death;
	FEFPBossRig Rig;
	FEFPBossPoseInput Input;
	float DeathBlendTime = 0.3f;

	friend struct FEFPBossAnimProxy;
};
