// One effect from the SplineEffect2 pack running along a spline of our own shape (a ring round a wheel, a star rail
// under the train, a helix round the kicking trooper).
//
// The pack's systems find their spline through a spline data interface ("User.Spline") that, unless bound, takes the
// first spline on the actor its component belongs to. So each effect is its own small actor - its spline is its root -
// and it is not attached to anything: it copies its parent's transform every frame instead (attaching would make the
// parent the effect's root actor and the system would read the parent's spline, or none). Each move also bumps the
// spline's version: the systems simulate on the GPU, which only gets the spline's transform when its shape changes.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPSplineFx.generated.h"

class USplineComponent;
class UNiagaraComponent;
class UNiagaraSystem;

UCLASS(NotPlaceable)
class FAPROJECT_API AEFPSplineFx : public AActor
{
	GENERATED_BODY()

public:
	AEFPSplineFx();

	/**
	 * Shapes the spline (points in this actor's space, start to end: the pack's effects run from the first point to
	 * the last) and sets the system. Speed is the pack's "Speed" (runs along the spline per second; 0.25 in its demo).
	 */
	void Setup(UNiagaraSystem* System, const TArray<FVector>& LocalPoints, bool bClosedLoop, float Speed);
	void SetSpeed(float Speed);
	/** Keeps this actor at Relative in Parent's space, every frame (and now). */
	void Follow(USceneComponent* Parent, const FTransform& Relative = FTransform::Identity);
	/** Starts the effect, or lets it die out. */
	void SetOn(bool bOn);
	bool IsOn() const { return bOn; }

	USplineComponent* GetSpline() const { return Spline; }
	UNiagaraComponent* GetFx() const { return Fx; }

	/** The pack's systems by name, e.g. "NS_Spline2". */
	static UNiagaraSystem* PackSystem(const TCHAR* Name);
	/** Spawns one in World following Parent. */
	static AEFPSplineFx* Spawn(UWorld* World, USceneComponent* Parent, const FTransform& Relative, UNiagaraSystem* System,
		const TArray<FVector>& LocalPoints, bool bClosedLoop, float Speed, bool bStartOn);

	virtual void Tick(float DeltaSeconds) override;

private:
	void SnapToParent();

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USplineComponent> Spline;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UNiagaraComponent> Fx;

	TWeakObjectPtr<USceneComponent> Parent;
	FTransform Relative = FTransform::Identity;
	bool bOn = false;
};
