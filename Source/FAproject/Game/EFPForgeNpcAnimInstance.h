// The 강화 NPC's animation without an Animation Blueprint (2026-11-26, the user: "npc가 망치로 깡깡"): her pack's
// idle, and over it the hammer arm (the left: she stands behind the anvil facing the camera, and the hammer comes in
// from the right of the screen) swung up and brought down onto the anvil - Swing 0 hanging as the idle has it, 1
// raised overhead, a strike driving it from 1 to Down. AEFPForge times the strikes.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "EFPForgeNpcAnimInstance.generated.h"

class UAnimSequence;

struct FEFPForgeNpcInput
{
	float LoopTime = 0.f;
	/** The arm turned at the shoulder (Weight 0..1 of the way) so the hand points along Dir from it (component space). */
	FVector Dir = FVector::UpVector;
	float Weight = 0.f;
	int32 UpperArm = INDEX_NONE;
	int32 LowerArm = INDEX_NONE;
	int32 Hand = INDEX_NONE;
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
	/** This frame's arm: the hand pointed along Dir from the shoulder (component space), Weight of the way from the idle. */
	void SetArm(const FVector& Dir, float Weight) { Input.Dir = Dir; Input.Weight = FMath::Clamp(Weight, 0.f, 1.f); }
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
};
