// A villain's animation without an Animation Blueprint: its idle loop, and over it two procedural layers the target
// drives (2026-11-19, the user: one about to be crushed sees it coming and tries to shield itself, helplessly; one
// struck straight on dies with the part that was struck thrown far back):
//  - the brace: the head turns to what is coming, the arms come up between it and the face (over the head for something
//    falling on it, a guard before the face for something coming at it), the body crouches and draws away, feet planted;
//  - the struck pose: the part that was hit bends far back along the hit (the head, the chest, the hips, the legs).
// Both are what the death "muscles" (the Physics Control plugin, AEFPTarget) drive the ragdoll toward, so a crushed one
// goes down holding its guard up and a struck one goes down arched back from the blow.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "EFPVillainAnimInstance.generated.h"

class UAnimSequence;
class USkeletalMesh;

/** Where a villain was struck. */
UENUM()
enum class EEFPStruckPart : uint8
{
	None,
	Head,
	Chest,
	Hips,
	Legs,
};

/** The bones the procedural layers move (mesh bone indices), found by name on either crew's skeleton. [0] left, [1] right. */
struct FAPROJECT_API FEFPVillainRig
{
	int32 Pelvis = INDEX_NONE;
	int32 Spine[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	int32 Neck = INDEX_NONE;
	int32 Head = INDEX_NONE;
	int32 Clavicle[2] = { INDEX_NONE, INDEX_NONE };
	int32 UpperArm[2] = { INDEX_NONE, INDEX_NONE };
	int32 Forearm[2] = { INDEX_NONE, INDEX_NONE };
	int32 Hand[2] = { INDEX_NONE, INDEX_NONE };
	int32 Thigh[2] = { INDEX_NONE, INDEX_NONE };
	int32 Calf[2] = { INDEX_NONE, INDEX_NONE };
	int32 Foot[2] = { INDEX_NONE, INDEX_NONE };
	/** The way the face looks, in the head bone's own frame (from the reference pose). */
	FVector HeadForward = FVector::ForwardVector;
	/** Standing height in mesh units (the top of the head). */
	float Height = 180.f;
	bool bValid = false;

	/** City of Brass' Biped (Bip001-*) or the Sci-Fi Troopers' UE-style names; ForwardCS: where the mesh faces. */
	static FEFPVillainRig Find(const USkeletalMesh* Mesh, const FVector& ForwardCS);
	/** Where a point on the body (mesh space) is: by height up the body. */
	EEFPStruckPart PartAtHeight(float HeightFraction) const;
};

/** What the layers need each frame (mesh component space). */
struct FEFPVillainPoseInput
{
	float Guard = 0.f;
	float Look = 0.f;
	FVector ThreatCS = FVector::ZeroVector;
	bool bOverhead = true;
	float Struck = 0.f;
	EEFPStruckPart Part = EEFPStruckPart::None;
	FVector HitDirCS = FVector::ZeroVector;
	float Time = 0.f;
};

struct FEFPVillainAnimProxy : public FAnimInstanceProxy
{
	FEFPVillainAnimProxy() = default;
	explicit FEFPVillainAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void ApplyLayers(FCompactPose& Pose) const;

	const UAnimSequence* Idle = nullptr;
	float IdleTime = 0.f;
	FEFPVillainRig Rig;
	FVector Forward = FVector::ForwardVector;
	FEFPVillainPoseInput In;
};

UCLASS(Transient, NotBlueprintable)
class FAPROJECT_API UEFPVillainAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** The idle it stands in, where the mesh faces in its own space, and where in the idle it starts. */
	void Setup(UAnimSequence* InIdle, const FVector& InForwardCS, float StartTime);
	/** The brace (0..1 each): how far the guard is up and the head on the threat, where that is (world), from above or not. */
	void SetBrace(float Guard, float Look, const FVector& ThreatWorld, bool bOverhead);
	/** Struck: how far into the struck pose (0..1), where, and the way the blow went (world). Frozen from the call on. */
	void SetStruck(float Amount, EEFPStruckPart Part, const FVector& HitDirWorld);
	/** The brace stops following the threat: its target pose stays as it is now (it has died in it). */
	void FreezeBrace() { bBraceFrozen = true; }

	const FEFPVillainRig& GetRig() const { return Rig; }
	const FEFPVillainPoseInput& GetInput() const { return Input; }
	/** Advances the idle now (tests; normally the mesh does it each tick). */
	void Advance(float DeltaSeconds);

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Idle;
	float IdleTime = 0.f;
	FVector ForwardCS = FVector::ForwardVector;
	FEFPVillainRig Rig;
	FEFPVillainPoseInput Input;
	FVector ThreatWorld = FVector::ZeroVector;
	bool bBraceFrozen = false;

	friend struct FEFPVillainAnimProxy;
};
