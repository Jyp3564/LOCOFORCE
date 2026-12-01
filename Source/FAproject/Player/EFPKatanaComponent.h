// The katana (spec: 카타나): a charge down the aim at 55 m/s that cuts on coming within 2.5 m of something (or when it
// runs out, or on a second click), one diagonal slash, then a short lunge. The blade reaches 14 m from the body; the cut
// plane holds the aim line and a fixed screen diagonal (40° down, upper left to lower right), so where the crosshair
// is, the cut goes. Everything the plane crosses inside the blade - a thin box 6 m along the sweep, from the contact
// to 6 m past it - is dealt with nearest first: targets and barrels die without stopping the blade, blocks are split
// while the grade's budget lasts (glass and wood 1, stone 2). Moved by the player, kinematically, like the kick.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/EFPTypes.h"
#include "EFPKatanaComponent.generated.h"

class AEFPBlockPiece;

enum class EEFPChargeStep : uint8
{
	Moving,
	Contact,   // ran into something
};

UCLASS()
class FAPROJECT_API UEFPKatanaComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// --- The charge ---
	void BeginCharge(const FVector& From, const FVector& Direction);
	/** One step. It never cuts by itself (only the second click does): Contact when it ran into something (stopped
	 *  against it: GetContactComponent), else Moving. There is no time limit: it runs until it meets something. */
	EEFPChargeStep StepCharge(float Dt);
	UPrimitiveComponent* GetContactComponent() const { return ContactComponent.Get(); }
	void EndCharge() { bCharging = false; }
	/** The charge steered (spec 돌진 중 미세 조향): the next steps go this way, and a cut now lies along it. */
	void SteerCharge(const FVector& Dir) { if (bCharging && !Dir.IsNearlyZero()) Direction = Dir.GetSafeNormal(); }
	bool IsCharging() const { return bCharging; }
	float GetChargeDistanceM() const { return ChargeDistance; }
	/** How far ahead the cut line looks (m): the charge itself has no limit. */
	float GetChargeRangeM() const;

	// --- The slash and the lunge after it ---
	/** Cuts from From along Direction with the grade's budget. */
	void Begin(const FVector& From, const FVector& Direction, EGaugeGrade Grade);
	/** The lunge: true when it ends (time, or anything solid in the way; it deals nothing). */
	bool Step(float Dt);
	void Cancel();

	bool IsActive() const { return bActive; }
	FVector GetCenter() const { return Center; }
	FVector GetDirection() const { return Direction; }
	/** Share of the lunge gone (drives the swing). */
	float GetProgress() const;
	bool Whiffed() const { return bWhiffed; }
	/** The middle of the last cut line: the contact pulled back onto the aim line, or (cutting the air) the blade's
	 *  reach in front of the body. The 6 m line runs across it along the diagonal (EFPKatanaMath::BladeAxes). */
	FVector GetSlashCentre() const { return SlashCentre; }
	int32 GetBodiesCut() const { return BodiesCut; }
	int32 GetOthersHit() const { return OthersHit; }
	/** The last cut's budget (the grade's cells) and how many of them its blocks took (the HUD's pips). */
	int32 GetBudgetTotal() const { return BudgetTotal; }
	int32 GetBudgetSpent() const { return BudgetSpent; }
	const TArray<TObjectPtr<AEFPBlockPiece>>& GetLastPieces() const { return LastPieces; }

	/** The first cuttable thing on the aim within Range (m; the blade's reach by default). */
	bool Probe(const FVector& From, const FVector& Dir, FHitResult& OutHit, float RangeM = -1.f) const;
	/**
	 * Where a charge along the aim would cut: the cut line laid on the surface (OutA - OutB). False when the charge
	 * would reach nothing cuttable.
	 */
	bool Preview(const FVector& From, const FVector& Dir, FVector& OutA, FVector& OutB, float RangeM = -1.f, AActor** OutActor = nullptr) const;

private:
	TWeakObjectPtr<UPrimitiveComponent> ContactComponent;
	void Cut(const FVector& From, const FVector& Contact, const FVector& Normal, int32 Budget);
	void WakeAround(const FVector& At, float RadiusM);

	bool bCharging = false;
	bool bActive = false;
	bool bWhiffed = false;
	FVector Center = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	FVector SlashCentre = FVector::ZeroVector;
	float ChargeElapsed = 0.f;
	float ChargeDistance = 0.f;
	float Elapsed = 0.f;
	int32 BodiesCut = 0;
	int32 OthersHit = 0;
	int32 BudgetTotal = 0;
	int32 BudgetSpent = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEFPBlockPiece>> LastPieces;
};
