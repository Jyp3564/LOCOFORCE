#include "Train/EFPTrain.h"
#include "Core/EFPSplineFx.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Core/EFPSound.h"

namespace
{
	// The assembled locomotive + tender in the pack's showcase map (Maps/Overview), from Tools/Train/dump_mika_layout.py.
	// Map space: the train runs toward +Y, its centreline at X = 1405.4; the exploded parts display (X < 0) is left out.
	struct FPart
	{
		const TCHAR* Mesh;
		FVector Loc;
		float Yaw;
		float ScaleX; // -1: the other side's copy, mirrored
		int32 Role;   // 0 static, 1 wheel, 2 side rod, 3 main rod, 4 piston rod
		float Radius; // wheels (cm)
	};
	const FPart GParts[] = {
		{ TEXT("SM_Mika_Boiler_Room"),    FVector(1406.5,  160.1, 321.6),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Container"),      FVector(1404.2, -585.5, 341.6),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Engine"),         FVector(1406.5,  909.1, 316.4),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Frame_1"),        FVector(1405.5, 1072.0, 170.7),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Frame_2"),        FVector(1414.0, -645.7,  99.4),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Coupling_1"),     FVector(1616.1,  871.9,  75.1),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Coupling_1"),     FVector(1194.8,  901.9,  75.1),    0.f, -1.f, 0, 0.f },
		{ TEXT("SM_Mika_Layer_1"),        FVector(1620.3, 1150.8, 163.4),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Layer_2"),        FVector(1190.6, 1150.8, 163.4),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Small_1"),        FVector(1195.0, 1330.5,  84.7),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Small_1"),        FVector(1616.0, 1330.5,  84.7),    0.f,  1.f, 0, 0.f },
		// (SM_Mika_stairs, the boarding steps hanging below the cab on both sides, left off: the user, 11-18)
		{ TEXT("SM_Mika_Stick_1"),        FVector(1611.8, 1365.7, 135.0),    0.f, -1.f, 0, 0.f },
		{ TEXT("SM_Mika_Stick_1"),        FVector(1199.2, 1365.7, 135.0),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Wheel_Barrel_1"), FVector(1610.1, 1409.5, 140.6),    0.f,  1.f, 0, 0.f },
		{ TEXT("SM_Mika_Wheel_Barrel_2"), FVector(1204.8, 1409.5, 140.6),    0.f,  1.f, 0, 0.f },
		// Driving wheels, the leading / trailing truck and the tender's wheels (each mesh is a whole axle)
		{ TEXT("SM_Mika_Wheel_1"),        FVector(1405.2,  675.5,  84.2),    0.f,  1.f, 1, 90.9f },
		{ TEXT("SM_Mika_Wheel_2"),        FVector(1405.2,  879.0,  84.2),    0.f,  1.f, 1, 90.9f },
		{ TEXT("SM_Mika_Wheel_1"),        FVector(1405.2, 1109.9,  84.2),    0.f,  1.f, 1, 90.9f },
		{ TEXT("SM_Mika_Wheel_1"),        FVector(1405.2, 1309.4,  84.2),    0.f,  1.f, 1, 90.9f },
		{ TEXT("SM_Mika_small_wheel"),    FVector(1405.6,  371.2,  56.5),    0.f,  1.f, 1, 55.0f },
		{ TEXT("SM_Mika_small_wheel"),    FVector(1405.2, 1653.2,  48.2),    0.f,  1.f, 1, 55.0f },
		{ TEXT("SM_Mika_Middle_wheel"),   FVector(1423.1, -178.3,  57.4),    0.f,  1.f, 1, 63.2f },
		{ TEXT("SM_Mika_Middle_wheel"),   FVector(1423.1, -408.2,  57.4),    0.f,  1.f, 1, 63.2f },
		{ TEXT("SM_Mika_Middle_wheel"),   FVector(1423.1, -770.0,  57.4),    0.f,  1.f, 1, 63.2f },
		{ TEXT("SM_Mika_Middle_wheel"),   FVector(1423.1,-1002.2,  57.4),    0.f,  1.f, 1, 63.2f },
		// Rods, right side (map X < centreline) and left
		{ TEXT("SM_Mika_Coupling_Rods_3"),FVector(1216.9,  986.3,  53.1),    0.f, -1.f, 2, 0.f },
		{ TEXT("SM_Mika_Coupling_Rods_3"),FVector(1594.1,  986.3,  53.1),    0.f,  1.f, 2, 0.f },
		{ TEXT("SM_Mika_Coupling_Rods_1"),FVector(1203.6, 1108.8,  68.1),    0.f,  1.f, 3, 0.f },
		{ TEXT("SM_Mika_Coupling_Rods_1"),FVector(1607.4, 1078.8,  68.1),    0.f, -1.f, 3, 0.f },
		{ TEXT("SM_Mika_Coupling_2"),     FVector(1198.0, 1001.3, 100.2),    0.f,  1.f, 4, 0.f },
		{ TEXT("SM_Mika_Coupling_2"),     FVector(1609.2,  971.3, 100.2),    1.f,  1.f, 4, 0.f },
	};
	const FVector GCentre(1405.4, 382.0, 310.0); // the whole train's middle, map space
	constexpr double DriveRadius = 90.9;
	constexpr double CrankRadius = 31.0;          // side rods hang this far below the axles at rest
	constexpr double MainRodLength = 414.6;

	// Driving wheels' places in the train frame (X forward, Y right, Z up) for the rim sparks
	const double GDriveX[] = { 675.5 - 382.0, 879.0 - 382.0, 1109.9 - 382.0, 1309.4 - 382.0 };
	constexpr double DriveAxleZ = 84.2 - 310.0;

	// The flatcars behind the tender (the user, 11-18; a second one 11-25): the tender's own underframe and its four
	// axles again, one car length further back each - its frame without the coal box. The launch deck stands on the
	// pair: lying along both while the train travels, turned across them to point at the island for the sortie.
	constexpr double CarGapCm = 60.0; // coupler gap between the cars
	constexpr int32 NumFlatcars = 2;
	// The presidential coach behind them (the user's Korean presidential coach pack, 2026-11-29): its parts as the pack's
	// showcase map assembles them (Tools/Train/build_coach.py writes the table). Map space: it runs along Y, its
	// middle at GCoachCentre (z: the rail its wheels stand on, RailBelowCm under the car's pivot).
	struct FCoachPart
	{
		const TCHAR* Mesh;
		FVector Loc;
		FRotator Rot;
		FVector Scale;
		int32 Group; // 0 body, 1 the lounge's near side (hidden for the character select), 2 wheelset
	};
	struct FCoachOverride
	{
		int32 Part;
		int32 Slot;
		const TCHAR* Material;
	};
#include "Train/EFPCoachParts.inl"
	const FVector GCoachCentre(2195.0, 187.5, 1.0 + AEFPTrain::RailBelowCm);
	constexpr double CarriageLengthCm = 3057.0;
	constexpr double CoachWheelRadius = 48.8;

	bool IsTenderUnderframe(const TCHAR* Mesh, const FVector& Loc)
	{
		return FCString::Strcmp(Mesh, TEXT("SM_Mika_Frame_2")) == 0
			|| (FCString::Strcmp(Mesh, TEXT("SM_Mika_Middle_wheel")) == 0 && Loc.Y < 0.0);
	}

	const UStaticMesh* PackMesh(const TCHAR* Mesh)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/KoreanRailroadMika3-161/Meshes/%s.%s"), Mesh, Mesh));
	}

	/** One car length (map space, along Y): the tender frame's length plus the coupler gap. */
	double CarPitch()
	{
		static double Pitch = 0.0;
		if (Pitch <= 0.0)
			if (const UStaticMesh* M = PackMesh(TEXT("SM_Mika_Frame_2")))
				Pitch = M->GetBoundingBox().GetSize().Y + CarGapCm;
		return Pitch > 0.0 ? Pitch : 1150.0;
	}

	/** Crank pin offset from its axle (map space: about X, the train running +Y) at wheel turn Angle (rad). */
	FVector Crank(double Angle)
	{
		return FQuat(FVector::XAxisVector, Angle).RotateVector(FVector(0.0, 0.0, -CrankRadius));
	}
}

AEFPTrain::AEFPTrain()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	// The cars' pivots, each at its car's middle; under each a copy of the pack map's frame: map +Y (the train's
	// forward) -> actor +X, the whole train's middle to the origin (so at rest every part is where it always was).
	const FRotator MapTurn(0.0, -90.0, 0.0);
	const FVector MapShift = -MapTurn.RotateVector(GCentre);
	static const TCHAR* PivotNames[NumCars] = { TEXT("LocoPivot"), TEXT("TenderPivot"), TEXT("FlatcarPivot"), TEXT("CarriagePivot") };
	for (int32 Car = 0; Car < NumCars; Car++)
	{
		CarPivots[Car] = CreateDefaultSubobject<USceneComponent>(PivotNames[Car]);
		CarPivots[Car]->SetupAttachment(Root);
		CarPivots[Car]->SetRelativeLocation(CarRest(Car));
	}
	auto MakeBody = [&](const TCHAR* Name, int32 Car)
	{
		USceneComponent* B = CreateDefaultSubobject<USceneComponent>(Name);
		B->SetupAttachment(CarPivots[Car]);
		B->SetRelativeRotation(MapTurn);
		B->SetRelativeLocation(MapShift - CarRest(Car));
		return B;
	};
	// The running sound, at the locomotive (UpdateRunningSound)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		Running = CreateDefaultSubobject<UAudioComponent>(TEXT("Running"));
		Running->SetupAttachment(CarPivots[0]);
		Running->bAutoActivate = false;
		Running->bOverrideAttenuation = true;
		Running->AttenuationOverrides.bAttenuate = true;
		Running->AttenuationOverrides.bSpatialize = true;
		Running->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
		Running->AttenuationOverrides.AttenuationShapeExtents = FVector(T.TrainRunningInnerM * 100.f, 0.f, 0.f);
		Running->AttenuationOverrides.FalloffDistance = T.TrainRunningFalloffM * 100.f;
	}
	Body = MakeBody(TEXT("Body"), 0);
	TenderBody = MakeBody(TEXT("TenderBody"), 1);
	FlatcarBody = MakeBody(TEXT("FlatcarBody"), 2);

	int32 Index = 0;
	for (const FPart& P : GParts)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%s_%d"), P.Mesh, Index++));
		// (map Y < 0: the tender behind the cab; the rest is the locomotive, its rods included)
		C->SetupAttachment(P.Loc.Y < 0.0 ? TenderBody.Get() : Body.Get());
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/KoreanRailroadMika3-161/Meshes/%s.%s"), P.Mesh, P.Mesh)));
		C->SetRelativeLocation(P.Loc);
		C->SetRelativeRotation(FRotator(0.0, P.Yaw, 0.0));
		C->SetRelativeScale3D(FVector(P.ScaleX, 1.0, 1.0));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		Parts.Add(C);
		if (P.Role == 1) Wheels.Add({ C, P.Radius });
		if (P.Role >= 2)
		{
			FRod R;
			R.C = C;
			R.Rest = P.Loc;
			R.RestRot = FRotator(0.0, P.Yaw, 0.0);
			R.Kind = P.Role - 2;
			R.Phase = P.Loc.X < GCentre.X ? 0.0 : HALF_PI; // the two sides' cranks a quarter turn apart
			R.Length = MainRodLength;
			Rods.Add(R);
		}
	}
	// The flatcars: the tender's underframe and axles again, one and two car lengths back
	for (int32 Car = 1; Car <= NumFlatcars; Car++)
	for (const FPart& P : GParts)
	{
		if (!IsTenderUnderframe(P.Mesh, P.Loc)) continue;
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Flatcar%d_%s_%d"), Car, P.Mesh, Index++));
		C->SetupAttachment(FlatcarBody);
		C->SetStaticMesh(const_cast<UStaticMesh*>(PackMesh(P.Mesh)));
		C->SetRelativeLocation(P.Loc - FVector(0.0, CarPitch() * Car, 0.0));
		C->SetRelativeRotation(FRotator(0.0, P.Yaw, 0.0));
		C->SetRelativeScale3D(FVector(P.ScaleX, 1.0, 1.0));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		Parts.Add(C);
		if (P.Role == 1) Wheels.Add({ C, P.Radius });
	}

	// The presidential coach at the tail (the user, 2026-11-29): the pack's parts where its showcase map has them, in a
	// frame turned so the map's +Y (the coach's length) runs back along the train and its lounge chairs (low map X) sit on
	// the train's left, the island's side. Its wheelsets turn with the rest (they roll toward the map's -Y here: the
	// other way round the frame's X than the Mika's, hence the negative radius).
	const FRotator CoachTurn(0.0, 90.0, 0.0);
	CoachBody = CreateDefaultSubobject<USceneComponent>(TEXT("CoachBody"));
	CoachBody->SetupAttachment(CarPivots[3]);
	CoachBody->SetRelativeRotation(CoachTurn);
	CoachBody->SetRelativeLocation(-CoachTurn.RotateVector(GCoachCentre));
	for (const FCoachPart& P : GCoachParts)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Coach_%s_%d"), P.Mesh, Index++));
		C->SetupAttachment(CoachBody);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PresidentialCoach/Meshes/%s.%s"), P.Mesh, P.Mesh)));
		C->SetRelativeLocationAndRotation(P.Loc, P.Rot);
		C->SetRelativeScale3D(P.Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		Parts.Add(C);
		if (P.Group == 1) CoachLoungeFront.Add(C);
		if (P.Group == 2) Wheels.Add({ C, -CoachWheelRadius });
	}
	for (const FCoachOverride& O : GCoachOverrides)
		if (O.Part >= 0 && O.Part < (int32)UE_ARRAY_COUNT(GCoachParts))
			if (UStaticMeshComponent* C = Parts[Parts.Num() - (int32)UE_ARRAY_COUNT(GCoachParts) + O.Part])
				C->SetMaterial(O.Slot, LoadObject<UMaterialInterface>(nullptr, O.Material));
}

void AEFPTrain::SetCoachLoungeFrontShown(bool bShown)
{
	for (UStaticMeshComponent* C : CoachLoungeFront)
		if (C) C->SetVisibility(bShown);
}

void AEFPTrain::BeginPlay()
{
	Super::BeginPlay();
	SpawnEffects();
}

void AEFPTrain::EndPlay(const EEndPlayReason::Type Reason)
{
	for (AEFPSplineFx* Fx : Effects)
		if (IsValid(Fx)) Fx->Destroy();
	Effects.Reset();
	Super::EndPlay(Reason);
}

void AEFPTrain::SetOrbit(const FVector& InAnchor, float InBearingDeg)
{
	Anchor = InAnchor;
	BearingDeg = InBearingDeg;
	Place();
}

FVector AEFPTrain::GetHeading() const
{
	// Counter-clockwise from above = the bearing yaw going down: d/dt (cos b, sin b) with b decreasing.
	const double B = FMath::DegreesToRadians((double)BearingDeg);
	return FVector(FMath::Sin(B), -FMath::Cos(B), 0.0);
}

FTransform AEFPTrain::PoseAt(const FVector& InAnchor, float InBearingDeg)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double B = FMath::DegreesToRadians((double)InBearingDeg);
	const FVector Pos = InAnchor + FVector(FMath::Cos(B), FMath::Sin(B), 0.0) * (T.TrainOrbitRadius * EFP::M) + FVector(0, 0, T.TrainAltitude * EFP::M);
	return FTransform(FVector(FMath::Sin(B), -FMath::Cos(B), 0.0).Rotation(), Pos);
}

FBox AEFPTrain::FlatcarLocal()
{
	// Both flatcars' frame bounds together, put where the train frame has them (map space -> train frame as Body does)
	static FBox Cached(ForceInit);
	if (Cached.IsValid) return Cached;
	const FTransform BodyXf(FRotator(0.0, -90.0, 0.0), -FRotator(0.0, -90.0, 0.0).RotateVector(GCentre));
	FBox Box(ForceInit);
	for (const FPart& P : GParts)
	{
		if (FCString::Strcmp(P.Mesh, TEXT("SM_Mika_Frame_2")) != 0) continue;
		if (const UStaticMesh* M = PackMesh(P.Mesh))
			for (int32 Car = 1; Car <= NumFlatcars; Car++)
				Box += M->GetBoundingBox().TransformBy(
					FTransform(FRotator(0.0, P.Yaw, 0.0), P.Loc - FVector(0.0, CarPitch() * Car, 0.0), FVector(P.ScaleX, 1.0, 1.0)) * BodyXf);
	}
	Cached = Box;
	return Cached;
}

void AEFPTrain::Place()
{
	const FTransform Xf = PoseAt(Anchor, BearingDeg);
	SetActorLocationAndRotation(Xf.GetLocation(), Xf.GetRotation());
}

void AEFPTrain::SetHover(bool bInHover, float EaseTime)
{
	bHover = bInHover;
	OrbitEaseRate = EaseTime > 0.f ? 1.f / EaseTime : 0.f;
	if (EaseTime <= 0.f) OrbitScale = bHover ? 0.f : 1.f;
}

void AEFPTrain::Advance(float Dt)
{
	const FEFPTuning& T = FEFPTuning::Get();
	Distance += T.TrainSpeed * EFP::M * Dt; // the wheels run even while it hovers
	if (bScripted)
	{
		WorkRunningGear();
		return;
	}
	if (OrbitEaseRate > 0.f) OrbitScale = FMath::FInterpConstantTo(OrbitScale, bHover ? 0.f : 1.f, Dt, OrbitEaseRate);
	if (OrbitScale > 0.f)
	{
		// (eased: the speed falls off smoothly into the stop and builds up out of it)
		const float S = OrbitScale * OrbitScale * (3.f - 2.f * OrbitScale);
		BearingDeg -= FMath::RadiansToDegrees(T.TrainSpeed / T.TrainOrbitRadius * Dt) * S;
		BearingDeg = FMath::UnwindDegrees(BearingDeg);
		Place();
	}
	WorkRunningGear();
}

void AEFPTrain::SetScripted(bool bOn)
{
	if (bOn == bScripted) return;
	bScripted = bOn;
	if (!bOn)
	{
		// every car back in its place, the train back on its circle
		for (int32 Car = 0; Car < NumCars; Car++)
			if (CarPivots[Car]) CarPivots[Car]->SetRelativeLocationAndRotation(CarRest(Car), FRotator::ZeroRotator);
		Place();
	}
}

void AEFPTrain::CarSpan(int32 Car, double& OutFront, double& OutBack)
{
	// Train frame X (cm): the locomotive from its front truck back to its cab; the tender from there to the flatcars'
	// coupler; the flatcars' frames.
	const FBox Flat = FlatcarLocal();
	const double FlatFront = Flat.IsValid ? Flat.Max.X : -1800.0, FlatBack = Flat.IsValid ? Flat.Min.X : -4000.0;
	constexpr double LocoFront = 1653.2 - 382.0 + 60.0, LocoBack = -470.0;
	switch (FMath::Clamp(Car, 0, NumCars - 1))
	{
	case 0: OutFront = LocoFront; OutBack = LocoBack; break;
	case 1: OutFront = LocoBack; OutBack = FlatFront + CarGapCm; break;
	case 2: OutFront = FlatFront; OutBack = FlatBack; break;
	default: OutFront = FlatBack - CarGapCm; OutBack = OutFront - CarriageLengthCm; break;
	}
}

FVector AEFPTrain::CarRest(int32 Car)
{
	double Front, Back;
	CarSpan(Car, Front, Back);
	return FVector((Front + Back) * 0.5, 0.0, 0.0);
}

USceneComponent* AEFPTrain::GetCarPivot(int32 Car) const
{
	return Car >= 0 && Car < NumCars ? CarPivots[Car].Get() : nullptr;
}

void AEFPTrain::SetCarPose(int32 Car, const FTransform& World)
{
	if (bScripted)
		if (USceneComponent* P = GetCarPivot(Car)) P->SetWorldLocationAndRotation(World.GetLocation(), World.GetRotation());
}

void AEFPTrain::SetScriptedPose(const FTransform& Xf)
{
	if (bScripted) SetActorLocationAndRotation(Xf.GetLocation(), Xf.GetRotation());
}

void AEFPTrain::WorkRunningGear()
{
	// Rolling forward (map +Y): each wheel's top goes forward, i.e. it turns by -distance / radius about the axle (X).
	for (const FWheel& W : Wheels)
		W.C->SetRelativeRotation(FQuat(FVector::XAxisVector, -Distance / W.Radius));

	const double Turn = -Distance / DriveRadius;
	for (const FRod& R : Rods)
	{
		const FVector Pin = Crank(Turn + R.Phase) - Crank(R.Phase); // the crank pin's move from rest
		switch (R.Kind)
		{
		case 0: // side rod: carried round by the cranks, never turning
			R.C->SetRelativeLocation(R.Rest + Pin);
			break;
		case 1: // main rod: rear end on the crank pin, front end on the crosshead sliding straight
		{
			const FVector Front(0.0, Pin.Y, 0.0);
			const FVector RestDir(0.0, R.Length, 0.0);
			const FVector Dir = RestDir + (Front - Pin);
			const FQuat Tilt = FQuat::FindBetweenNormals(RestDir.GetSafeNormal(), Dir.GetSafeNormal());
			R.C->SetRelativeLocationAndRotation(R.Rest + (Pin + Front) * 0.5, Tilt * R.RestRot.Quaternion());
			break;
		}
		default: // piston rod: slides with the crosshead
			R.C->SetRelativeLocation(R.Rest + FVector(0.0, Pin.Y, 0.0));
			break;
		}
	}
}

void AEFPTrain::SpawnEffects()
{
	UWorld* World = GetWorld();
	if (!World || Effects.Num() > 0) return;

	// A ribbon of starlight under each row of wheels, from the front truck back past the flatcars: the train runs on it.
	// One length per car, carried by that car (they bend apart when the cars do, in the title's aerobatics); the last
	// trails 24 m behind the carriage.
	for (int32 Car = 0; Car < NumCars; Car++)
	{
		double FrontX, BackX;
		CarSpan(Car, FrontX, BackX);
		if (Car == NumCars - 1) BackX -= 2400.0;
		for (const double Side : { -72.0, 72.0 })
		{
			TArray<FVector> Line;
			for (double X = FrontX; X >= BackX; X -= 200.0) Line.Add(FVector(X, Side, -RailBelowCm));
			if (AEFPSplineFx* Fx = AEFPSplineFx::Spawn(World, CarPivots[Car], FTransform(-CarRest(Car)), AEFPSplineFx::PackSystem(TEXT("NS_Spline2")), Line, false, 0.25f, true))
				Effects.Add(Fx);
		}
	}

	// A spark running round each driving wheel's rim on both faces, turning with it (top going forward).
	const FEFPTuning& T = FEFPTuning::Get();
	const float RevsPerSecond = T.TrainSpeed * EFP::M / (2.f * PI * DriveRadius);
	for (const double X : GDriveX)
	{
		for (const double Side : { -84.0, 84.0 })
		{
			TArray<FVector> Ring;
			constexpr int32 N = 24;
			for (int32 i = 0; i < N; i++)
			{
				const double A = 2.0 * PI * i / N;
				Ring.Add(FVector(X + (DriveRadius + 4.0) * FMath::Sin(A), Side, DriveAxleZ + (DriveRadius + 4.0) * FMath::Cos(A)));
			}
			if (AEFPSplineFx* Fx = AEFPSplineFx::Spawn(World, CarPivots[0], FTransform(-CarRest(0)), AEFPSplineFx::PackSystem(TEXT("NS_Spline4")), Ring, true, RevsPerSecond, true))
				Effects.Add(Fx);
		}
	}
}

void AEFPTrain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Advance(DeltaSeconds);
	UpdateRunningSound(DeltaSeconds);
}

void AEFPTrain::UpdateRunningSound(float Dt)
{
	// Heard while it goes round (OrbitScale 1), eased out as it slows to hover; not while the title flies it (scripted).
	const FEFPTuning& T = FEFPTuning::Get();
	RunningLevel = FMath::FInterpTo(RunningLevel, bScripted ? 0.f : OrbitScale, Dt, 3.f);
	if (!Running) return;
	if (!Running->Sound) Running->SetSound(EFPSound::TrainRunning());
	if (RunningLevel > 0.02f)
	{
		if (!Running->IsPlaying()) Running->Play();
		Running->SetVolumeMultiplier(RunningLevel * T.TrainRunningVolume);
		Running->SetPitchMultiplier(FMath::Lerp(0.85f, 1.f, OrbitScale));
	}
	else
	{
		if (Running->IsPlaying()) Running->Stop();
	}
}
