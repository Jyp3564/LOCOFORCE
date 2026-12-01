// The title screen's film (the user, 2026-11-25): the flying train flies aerobatics over the sea by the island, shot
// like an action film, to the sound of the train running (and no other sound). It comes on slow and the engine yanks
// the cars after it, snakes through banked S-turns, dives at the sea and pulls up to skim it, pulls a full loop off the
// water, and rushes over the camera; a white fade, and it starts again. The launch deck lies along the flatcars.
//
// Not one rigid piece (the user: the engine pulls and the rest follow, with the jolt): the locomotive, the tender and
// the flatcars under the deck are three cars (AEFPTrain::NumCars), each set on the one path the engine has flown, its
// own length behind the one in front, plus a coupler slack that stretches when the engine pulls harder, closes up when
// it brakes, knocks against the buffers and swings back. So the cars bank into the turns one after another, and bend
// through the dive and the loop.
//
// The path is worked out once (fixed steps; heading, pitch and the turns' bank) and kept by distance along it, its
// height set so the skim runs a few metres over the sea. Cuts, never blends: a still camera in the sky as it comes on;
// a drone flying its path behind it through the S-turns; a still camera low over the sea where it pulls out of the
// dive; a wide still camera off the loop's side; a camera just under its path as it rushes over. The clock is real time
// (hitches clamped). Rejected before (the user, same day): RyuPerf's backflips, the 360° roll, the cobra, the deck
// turned across, all other sounds.
//
// Passengers (the user's next ask): Grandma and RyuPerf ("무대 류") ride the deck, cut in between the train's shots.
// Grandma is perfectly at ease (no walking, the user): she throws the tumbling pass down the deck and leaps off its back
// end with its salto, later drops back in out of nowhere, lands, and throws the whole pass again through the loop; RyuPerf is
// flustered - hurrying about, thrown about by the jolts, arms windmilling as it dives, crouched and clinging through the
// turns and the loop. Their clips (Tools/Anim/retarget_title_clips.py: the mannequin's in-place walk, the bundle's rail
// crouch, flail, stumble) are root-locked; their path down the deck is scripted here (FPassenger segments). Deck shots:
// Grandma walking toward the camera, RyuPerf flailing (a hand-held shake), both at once from the deck's back end as the
// loop begins, Grandma strolling upside down at the loop's top.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/EFPBlink.h"
#include "EFPTitleScene.generated.h"

class AEFPTrain;
class AEFPLaunchRail;
class UAudioComponent;

UCLASS()
class FAPROJECT_API AEFPTitleScene : public AActor
{
	GENERATED_BODY()

public:
	AEFPTitleScene();

	/** Takes the train out of its orbit for the film (the deck rides the flatcars meanwhile); it flies by IslandCentre. */
	void Build(AEFPTrain* InTrain, AEFPLaunchRail* InRail, const FVector& IslandCentre);
	/** From the start again. */
	void Restart();

	/** The camera this frame (world): where, looking where, Fov in the camera manager's terms. */
	void GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const;
	/** Depth of field: none. */
	void GetFocus(float& OutDistanceCm, float& OutFstop) const { OutDistanceCm = 0.f; OutFstop = 4.f; }
	/** The white over the picture (0..1): fading out at the end of the film and in at its start. */
	float GetFade() const;
	/** Which shot is on (0..9: the train's and the passengers' by turns); changes are cuts. */
	int32 GetShot() const { return Shot; }
	float GetClock() const { return Clock; }
	static float Length();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** A point of the path: when the engine is there, how far along (cm), where, which way (with the turn's bank). */
	struct FSample
	{
		float Time = 0.f;
		double S = 0.0;
		FVector Pos = FVector::ZeroVector;
		FQuat Q = FQuat::Identity;
		float Speed = 0.f;
	};
	/** One stretch of a passenger's part: from Start (film s) until the next one, a clip (Rate, looping), going from
	 *  From to To on the deck (rail frame, m; standing still: facing FaceYaw, deg in the rail frame, 0 = toward the lip),
	 *  ZOffset m lowered/raised (airborne clips played standing). */
	struct FSegment
	{
		/** Move: as above. Tumble: the clip from ClipFrom at its own speed, carried by its root's travel from From
		 *  (facing FaceYaw); with a LandClip, it is placed so the clip's moment LandClip (the salto pushing off) comes at
		 *  To - the deck's end - and from there it flies off and falls away. Gone: unseen. Drop: the clip from ClipFrom,
		 *  falling in from DropHeight m up so as to land at To as the clip reaches LandClip, facing FaceYaw.
		 *  bChain: starts where the segment before it leaves off (a Move standing still: where the next one starts). */
		enum class EKind : uint8 { Move, Tumble, Gone, Drop };
		float Start = 0.f;
		const TCHAR* Clip = nullptr;
		float Rate = 1.f;
		FVector2D From = FVector2D::ZeroVector;
		FVector2D To = FVector2D::ZeroVector;
		float FaceYaw = 0.f;
		float ZOffset = 0.f;
		EKind Kind = EKind::Move;
		float ClipFrom = 0.f;
		float LandClip = 0.f;
		float DropHeight = 0.f;
		bool bChain = false;
	};
	struct FPassenger
	{
		class USkeletalMeshComponent* Mesh = nullptr;
		int32 Character = 0;
		TArray<FSegment> Segments;
		int32 Current = -1;
		FEFPBlink Blink;
	};
	void AddPassenger(const TCHAR* Id, TArray<FSegment>&& Segments);
	void PosePassengers();
	/** A passenger's head / chest (world). */
	FVector PassengerPoint(int32 Index, double Up) const;
	/** A point in the deck's frame (rail actor; m) in the world. */
	FVector Deck(double X, double Y, double Z) const;

	void BuildPath();
	FSample AtTime(float T) const;
	FSample AtDistance(double S) const;
	/** The cars along the path for the clock now (and the couplers' slack, stepped by Dt). */
	void PlaceCars(float Dt);
	static FQuat Level(const FQuat& Q);
	FVector CarWorld(int32 Car) const;

	UPROPERTY(Transient)
	TObjectPtr<AEFPTrain> Train;
	UPROPERTY(Transient)
	TObjectPtr<AEFPLaunchRail> Rail;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Running;
	TArray<FPassenger> Passengers;
	UPROPERTY(Transient)
	TArray<TObjectPtr<class USkeletalMeshComponent>> PassengerMeshes;
	FVector Island = FVector::ZeroVector;
	/** The path, every fixed step from the start (and straight back before it, for the cars behind at the start). */
	TArray<FSample> Path;
	int32 PathStart = 0; // index of Time 0
	int32 Shot = -1;
	float Clock = 0.f;
	double LastReal = 0.0;
	/** Each car's coupler slack behind the one in front (cm, + stretched) and how fast it changes. */
	float Slack[3] = { 0.f, 0.f, 0.f };
	float SlackRate[3] = { 0.f, 0.f, 0.f };
	/** Fixed cameras (still in the sky / over the sea). */
	FVector ApproachCam = FVector::ZeroVector;
	FVector DiveCam = FVector::ZeroVector;
	FVector LoopCam = FVector::ZeroVector;
	FVector LoopCentre = FVector::ZeroVector;
	FVector FlybyCam = FVector::ZeroVector;
};
