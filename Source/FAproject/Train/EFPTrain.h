// The flying steam train (spec: 발사대: 하늘을 나는 기관차). The Mika 3-161 locomotive and its tender, put together
// from the pack's parts as in its showcase map (Tools/Train/dump_mika_layout.py), circling the island at 268 m,
// 72 m up, 20 m/s, counter-clockwise seen from above: the launch rail rides at its side (EFPGameMode). It goes round
// while the player picks where to go from, and eases to a stop (hovering, wheels still turning) once the trooper starts
// gathering power, so the run and its dust happen on a still rail; it goes on again for the next attempt.
//
// Its wheels turn and its rods work as if it ran on rails, and it runs on stars: a ribbon of starlight under each
// row of wheels and a spark running round every driving wheel's rim (the SplineEffect2 pack).
//
// Actor frame: X the train's forward (its heading), Y its right, Z up; origin at the middle of the whole train
// (lengthwise, across, and heightwise). Its left side faces the island.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPTrain.generated.h"

class UStaticMeshComponent;
class AEFPSplineFx;

/**
 * The lounge of the presidential coach (the train's last car, the user's Korean presidential coach pack, 2026-11-29) in
 * the car pivot's frame (AEFPTrain::GetCarPivot(3); cm, X the train's forward, Y its right, Z up): the pack's own three
 * yellow armchairs in a row under the left wall's windows (the island's side), facing across the car - the character
 * select's seats. From the pack's showcase map (Tools/Train/build_coach.py; the chair measured off its mesh).
 */
struct FEFPCoachLounge
{
	static constexpr double FloorZ = 135.7 - 318.0;              // (the map's rail level is z 1; the pivot is RailBelowCm over it)
	static constexpr double SeatUp = 44.0;                       // the cushion over the floor
	static constexpr double ArmUp = 68.0;                        // the armrests' tops over the floor, 30 cm either side of the middle
	static constexpr double CeilingZ = 422.0 - 318.0;
	static constexpr double ChairY = 2126.9 - 2195.0;            // the chairs' middles; the seat back's face is 14 cm behind, the front edge 36 before
	static constexpr double FarWallY = 150.0;                    // the other wall's inner face
	static constexpr int32 Chairs = 3;
	static constexpr double ChairX[Chairs] = { -(1176.5 - 187.5), -(1107.4 - 187.5), -(1038.2 - 187.5) }; // tail-most first: the left one as the select's camera sees them
	static constexpr double BackX = -(1412.0 - 187.5), FrontX = -(700.0 - 187.5); // the lounge, end wall to end wall
};

UCLASS()
class FAPROJECT_API AEFPTrain : public AActor
{
	GENERATED_BODY()

public:
	AEFPTrain();

	/** Puts the train on its circle round Anchor at BearingDeg (Unreal yaw from the anchor out to the train). */
	void SetOrbit(const FVector& Anchor, float BearingDeg);
	/** Stops on the circle (true) or goes on round it (false), at once or easing over EaseTime s. The wheels keep
	 *  turning either way. */
	void SetHover(bool bInHover, float EaseTime = 0.f);
	/** 1 going round at full speed, 0 hovering. */
	float GetOrbitScale() const { return OrbitScale; }
	bool IsHovering() const { return bHover; }
	/** Advances along the circle by Dt (also called by Tick). */
	void Advance(float Dt);
	/**
	 * The title screen's aerobatics (2026-11-25): while scripted the train stays wherever SetScriptedPose puts it (the
	 * orbit stands still; its wheels and their sparks still turn). Off: back on its circle where it was, every car back
	 * in its place.
	 */
	void SetScripted(bool bOn);
	bool IsScripted() const { return bScripted; }
	void SetScriptedPose(const FTransform& Xf);

	/**
	 * The cars (2026-11-25, the user: not one rigid piece - the engine pulls, the rest follow): 0 the locomotive, 1 the
	 * tender, 2 the two flatcars under the launch deck (one rigid span), 3 the passenger carriage at the tail (the user,
	 * 2026-11-29: the character select happens inside it - FEFPCoachLounge). Each hangs from its own pivot at its middle on
	 * the train's centreline; in play they sit at CarRest and the train is one piece. Scripted, each can be put
	 * anywhere (SetCarPose, world): the title flies them along one path, each following the one in front.
	 */
	static constexpr int32 NumCars = 4;
	/** A car's pivot in the train frame (cm), at rest. */
	static FVector CarRest(int32 Car);
	/** Its front and back ends along the train frame's X (cm). */
	static void CarSpan(int32 Car, double& OutFront, double& OutBack);
	USceneComponent* GetCarPivot(int32 Car) const;
	/** The coach lounge's round desk and near chairs (the character select hides them: its camera stands there). */
	void SetCoachLoungeFrontShown(bool bShown);
	void SetCarPose(int32 Car, const FTransform& World);

	float GetBearingDeg() const { return BearingDeg; }
	FVector GetAnchor() const { return Anchor; }
	/** Unit heading along the circle (counter-clockwise from above). */
	FVector GetHeading() const;
	/** Total distance run (cm) - what the wheels have rolled. */
	double GetDistanceRun() const { return Distance; }
	const TArray<TObjectPtr<AEFPSplineFx>>& GetEffects() const { return Effects; }

	/** The train's transform at Bearing round Anchor (where Place puts it). */
	static FTransform PoseAt(const FVector& Anchor, float BearingDeg);
	/** The two flatcars behind the tender (both frames' bounds together) in the train frame (cm): the launch deck
	 *  stands on the pair, turning about its middle. */
	static FBox FlatcarLocal();

	/** How far the wheels' lowest point is below the origin (cm): where it would ride on a rail. */
	static constexpr double RailBelowCm = 317.0;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FWheel
	{
		UStaticMeshComponent* C = nullptr;
		double Radius = 0.0;
	};
	struct FRod
	{
		UStaticMeshComponent* C = nullptr;
		FVector Rest = FVector::ZeroVector; // rest place in the body (pack map) space
		FRotator RestRot = FRotator::ZeroRotator;
		double Phase = 0.0;  // crank phase (rad) of its side
		int32 Kind = 0;      // 0 side rod (circles with the crank), 1 main rod (crank to crosshead), 2 piston rod (slides)
		double Length = 0.0; // main rod only
	};

	void Place();
	void WorkRunningGear();
	void SpawnEffects();

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> Root;
	/** Holds the parts at their pack-map places, turned and moved so the train's middle is at the origin. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> Body;
	/** The cars' pivots (children of Root) and, under the tender's and the flatcars', their own copies of Body's frame. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> CarPivots[4]; // (NumCars)
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> TenderBody;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> FlatcarBody;
	/** The coach: its parts at their pack-map places (as Body holds the Mika's), turned so its lounge chairs sit on the train's left. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> CoachBody;
	/** The lounge's near side (round desk, three chairs): hidden while the character select's camera stands there. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> CoachLoungeFront;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AEFPSplineFx>> Effects;

	TArray<FWheel> Wheels;
	TArray<FRod> Rods;

	FVector Anchor = FVector::ZeroVector;
	float BearingDeg = 180.f;
	bool bHover = false;
	bool bScripted = false;
	float OrbitScale = 1.f;
	float OrbitEaseRate = 0.f; // per s; 0 = no easing in progress
	double Distance = 0.0;
	/** Its running sound while it goes round (2026-12-03, the user: the train heard while it moves): SW_TrainRunning, 3D at
	 *  the locomotive, eased out as it stops to hover and silent while scripted (the title has its own). */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UAudioComponent> Running;
	float RunningLevel = 0.f;
	void UpdateRunningSound(float Dt);
public:
	float GetRunningSoundLevel() const { return RunningLevel; }
};
