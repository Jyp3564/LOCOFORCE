// Straight-line kick with a power budget (spec: 킥). Each step: resolve bodies already overlapping the kick sphere,
// then sweep along this step's path and resolve hits nearest first. Stepped by the player; moves kinematically.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/EFPTypes.h"
#include "EFPKickComponent.generated.h"

class AEFPDamageableBody;
class UPrimitiveComponent;

UCLASS()
class FAPROJECT_API UEFPKickComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** CenterUE is the body centre; Power the starting budget (gauge × altitude); Grade the gauge's, for the hit's feel
	 *  (hitstop, shake, sound: FEFPTuning KickHitstop ...). */
	void Begin(const FVector& CenterUE, const FVector& Direction, float Power, EGaugeGrade Grade = EGaugeGrade::Good);
	void Cancel() { bActive = false; }
	/** Ends it having met nothing (out of the play area): no shockwave, impact frame, hitstop or boom - nothing was hit. */
	void Whiff();
	/** This kick ended on nothing (tests). */
	bool HasWhiffed() const { return bWhiffed; }
	/** The dash steered (spec 돌진 중 미세 조향): the next steps sweep this way. Power is untouched. */
	void SteerTo(const FVector& Dir) { if (!Dir.IsNearlyZero()) Direction = Dir.GetSafeNormal(); }
	/** Advances one step of Dt game seconds. Returns true when the kick ended during it. */
	bool Step(float Dt);

	bool IsActive() const { return bActive; }
	FVector GetCenter() const { return Center; }
	/** The blast went off this kick (where its shockwave hit; tests: spawned systems can't be seen headless). */
	bool HasBlasted() const { return bBlasted; }
	/** Impact frames played where the kick met a body (KickHitBlastScale; tests). */
	int32 GetHitBlasts() const { return HitBlasts; }
	/** Real time of this kick's first contact (-1: none yet), and how many kicks have made contact (dev frame shots). */
	double GetContactStamp() const { return ContactStamp; }
	static int32 ContactCount;
	FVector GetDirection() const { return Direction; }
	float GetPower() const { return Power; }
	float GetInitialPower() const { return InitialPower; }
	int32 GetBodiesDestroyed() const { return BodiesDestroyed; }
	int32 GetBodiesShoved() const { return BodiesShoved; }
	EGaugeGrade GetGrade() const { return Grade; }

private:
	/** Returns true if the kick must stop at this contact. */
	bool Resolve(UPrimitiveComponent* Comp, const FVector& At);
	void Shove(AEFPDamageableBody* Body, const FVector& At, float PowerIn);
	void PushAround(const FVector& At);
	void FeedbackHit();
	void SpawnBlast(const FVector& At, float Scale);
	void End();

	bool bActive = false;
	FVector Center = FVector::ZeroVector;
	FVector StartCenter = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	float Power = 0.f;
	float InitialPower = 0.f;
	float Elapsed = 0.f;
	EGaugeGrade Grade = EGaugeGrade::Good;
	int32 Hitstops = 0;
	float ShakenAt = -1.f;
	int32 HitBlasts = 0;
	double ContactStamp = -1.0;
	bool bContacted = false;
	bool bBlasted = false;
	bool bWhiffed = false;
	/** The kick was spent on (or stopped by) a body, not the ground: it ends without a shockwave. */
	bool bStoppedByBody = false;
	int32 BodiesDestroyed = 0;
	int32 BodiesShoved = 0;
	TSet<TWeakObjectPtr<AEFPDamageableBody>> Processed;
};
