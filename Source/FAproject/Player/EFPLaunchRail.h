// The launch deck on the flatcar coupled behind the flying train's tender (spec: 발사대; moved there 2026-11-18 at the
// user's word - it used to be a 63 m rail beside the train). It lies across the flatcar, its middle over the car's
// middle (2026-11-19, the user: it used to start near the car's outer edge and reach far out on the island side), so it
// overhangs both sides alike; the trooper still starts at its back end, out past the car's outer edge. It always points
// at the island centre: a 10 m flat run, then a ski-jump curve to the lip 1.1 m higher, leaving at 10°. Only the deck
// top collides (Ground); the ride line is probed off it. (The train's orbit is pulled in so the lip is still about
// 200 m from the structure, where the old rail's was.)
//
// Since 2026-11-25 (the user) it stands on a pair of flatcars and turns about its middle over theirs: lying along the
// train while it travels (the first look at a stage), turned across to the island by Space (PoseOnTrain, SetTurn).
//
// Rail-local frame: X toward the island, Z up, origin at the rail start (PadStart) on the rail top.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/EFPRampPath.h"
#include "EFPLaunchRail.generated.h"

class UStaticMeshComponent;

UCLASS()
class FAPROJECT_API AEFPLaunchRail : public AActor
{
	GENERATED_BODY()

public:
	AEFPLaunchRail();

	// --- Shape (spec numbers, metres) ---
	static constexpr float FlatLengthM = 10.f;
	static constexpr float CurveLengthM = 12.f;
	static constexpr float LipRiseM = 1.1f;   // (2.2 at 20° until 2026-12-03: half the rise for half the angle keeps the curve a plain ramp)
	static constexpr float TakeoffDeg = 10.f; // = FEFPTuning::LaunchPitch
	static constexpr float WidthM = 4.f;
	static constexpr float ThicknessM = 0.4f;
	static constexpr float BehindStartM = 1.f;       // deck behind the start line
	static constexpr float DeckLiftM = 0.3f;         // deck top over the flatcar's deck
	/** The deck's middle, this far ahead of the start line (m): it sits over the middle of the flatcar. */
	static constexpr float DeckMiddleM = (FlatLengthM + CurveLengthM - BehindStartM) * 0.5f;

	/** Rail-top height above the rail start at horizontal distance S (m) from it. */
	static float ProfileM(float S);
	/** Slope dZ/dS at S. */
	static float SlopeAt(float S);

	/**
	 * Puts the deck behind the tender of the train at Bearing round the structure anchor (the train's place: see
	 * AEFPTrain::PoseAt; 180 = the spec's front), turned Turn of the way to the anchor (see PoseOnTrain).
	 */
	void PlaceAtBearing(const FVector& AnchorUE, float BearingDeg, float Turn = 1.f);

	/**
	 * The deck's place in the train frame (2026-11-25, the user): it turns about its middle, over the middle of the
	 * two flatcars. Turn 0 lies along them, its lip toward the locomotive (how it travels; the first look at a
	 * stage); 1 across them, pointing at the island centre (scouting and the sortie). Linear in the yaw.
	 */
	static FTransform PoseOnTrain(float Turn);
	/** Turns the deck on the train it is attached to (it keeps its place on it otherwise). */
	void SetTurn(float Turn);
	float GetTurn() const { return TurnNow; }
	/** Where the deck start is / which way it points once turned to the island (the briefing camera frames on it). */
	FVector GetAimStart() const;
	FVector GetAimForward() const;

	/**
	 * The deck turning (2026-12-03, the user: "점프대가 회전할 때 중장비가 회전하는 소리"): a heavy turntable motor
	 * (SW_DeckTurn, Tools/Audio/make_deck_turn.py) while it goes round, Level 0..1 = how fast it goes now (0: off,
	 * faded out); TurnClunk is the knock of it setting off (bStop false) or locking in place (true).
	 */
	void SetTurnMotor(float Level);
	void TurnClunk(bool bStop);

	/** Builds the ride line off the rail top. Call after placing (collision must be up to date). */
	FEFPRampPath BuildRidePath() const;

	FVector GetPadStart() const;
	FVector GetPadEnd() const;
	/** Unit flat direction toward the island. */
	FVector GetForward() const;

	/**
	 * The lamps along the boards (the user, 2026-11-27): dark at first, lit a pair at a time - one each side - as the
	 * run goes by. Lights every pair up to UpToM metres along the deck from the start line and darkens the rest
	 * (below 0: all dark; past the lip: all lit, the red pair at the lip too).
	 */
	void SetLampsLit(double UpToM);
	/** How far along the deck (m from the start line) a world point is. */
	double AlongDeckM(const FVector& World) const;
	int32 GetLampPairs() const { return LampPairs.Num(); }
	int32 GetLampPairsLit() const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	void BuildPieces();
	/**
	 * The deck's dressing (2026-11-19, "점프대 비주얼 업그레이드"): plate seams, hazard edges, a start line, chevrons
	 * toward the island, a striped lip, side boards, a cantilever truss under each edge off the flatcar, a row of
	 * lamps sweeping toward the lip and two pennants. All instanced, no collision and none of it in Pieces, so the
	 * ride line and what the trooper runs on are the plain deck's as before.
	 */
	void BuildDressing();
	class UInstancedStaticMeshComponent* AddGroup(UStaticMesh* Mesh, const FLinearColor& Color, bool bShadow);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	/** A pair of lamps, one each side: its lit instances (the lamp material) and its dark ones, shown one or the other. */
	struct FLampPair
	{
		double S = 0.0;
		TWeakObjectPtr<class UInstancedStaticMeshComponent> Lit;
		int32 LitIndex[2] = { INDEX_NONE, INDEX_NONE };
		int32 DarkIndex[2] = { INDEX_NONE, INDEX_NONE };
		FTransform At[2];
		bool bLit = true;
	};
	TArray<FLampPair> LampPairs;
	TWeakObjectPtr<class UInstancedStaticMeshComponent> DarkLamps;
	float TurnNow = 1.f;
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> TurnMotor;
	UPROPERTY(Transient)
	TObjectPtr<class USoundBase> TurnStartSound;
	UPROPERTY(Transient)
	TObjectPtr<class USoundBase> TurnStopSound;
	/** The train's transform under the deck (its attach parent, else the train pose it was last placed on). */
	FTransform TrainXf() const;
	FTransform PlacedTrain = FTransform::Identity;
};
