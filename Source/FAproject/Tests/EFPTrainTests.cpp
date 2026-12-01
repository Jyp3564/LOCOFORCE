// The flying train (spec: 발사대). Run: Automation RunTests EFP.Train

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Train/EFPTrain.h"
#include "Player/EFPLaunchRail.h"
#include "Player/EFPPlayer.h"
#include "Core/EFPSplineFx.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Components/SplineComponent.h"
#include "NiagaraComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TrainFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTrainOrbit, "EFP.Train.CirclesTheIslandCounterClockwise", TrainFlags)
bool FEFPTrainOrbit::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPTestWorld W;
	const FVector Anchor = W.Stage->GetActorLocation();
	AEFPTrain* Train = W.World->SpawnActor<AEFPTrain>();
	Train->SetOrbit(Anchor, T.TrainStartBearing);

	const FVector P0 = Train->GetActorLocation();
	TestTrue(TEXT("starts at the front (Unreal -X of the island)"), (P0 - Anchor).X < -(T.TrainOrbitRadius - 1.f) * EFP::M);
	W.Step(1.f);
	const FVector P1 = Train->GetActorLocation();
	FVector Flat = P1 - Anchor;
	Flat.Z = 0.0;
	TestNearlyEqual(TEXT("orbit radius 268 m"), (float)(Flat.Size() / EFP::M), T.TrainOrbitRadius, 0.05f);
	TestNearlyEqual(TEXT("altitude 72 m"), (float)((P1.Z - Anchor.Z) / EFP::M), T.TrainAltitude, 0.01f);
	TestNearlyEqual(TEXT("20 m/s"), (float)((P1 - P0).Size() / EFP::M), T.TrainSpeed, 0.1f);
	// Counter-clockwise seen from above in Unity terms (+X toward +Z) is Unreal +Y toward +X: the bearing yaw drops.
	TestNearlyEqual(TEXT("bearing goes down by v/R"), T.TrainStartBearing - Train->GetBearingDeg(),
		FMath::RadiansToDegrees(T.TrainSpeed / T.TrainOrbitRadius), 0.05f);
	// (the 1 s chord leans half the turn, about 2°, off the heading at its end)
	TestTrue(TEXT("faces along its way"), (Train->GetActorForwardVector() | (P1 - P0).GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(3.0)));
	FVector Out = Flat.GetSafeNormal();
	TestTrue(TEXT("its left side faces the island"), (Train->GetActorRightVector() | Out) > 0.99);

	// Hovering for a sortie: stays put, the wheels still turn
	Train->SetHover(true);
	const double Run0 = Train->GetDistanceRun();
	W.Step(0.5f);
	TestTrue(TEXT("hovers in place"), Train->GetActorLocation().Equals(P1, 0.1));
	TestTrue(TEXT("wheels keep turning"), Train->GetDistanceRun() - Run0 > 9.0 * EFP::M);

	// The launch deck: on the flatcar behind the tender, pointing at the island
	AEFPLaunchRail* Rail = W.World->SpawnActor<AEFPLaunchRail>();
	Rail->PlaceAtBearing(Anchor, Train->GetBearingDeg());
	const FVector Local = Train->GetActorTransform().InverseTransformPosition(Rail->GetPadStart());
	TestTrue(TEXT("behind the train's middle"), Local.X < -5.0 * EFP::M);
	TestTrue(TEXT("starts out past the car's outer edge"), Local.Y > AEFPTrain::FlatcarLocal().Max.Y);
	// (at the pair of flatcars' middle, ~27 m behind the train's, the island centre is ~7° off the train's radial)
	FVector ToIsland = Anchor - Rail->GetPadStart();
	ToIsland.Z = 0.0;
	TestTrue(TEXT("facing the island"), (Rail->GetForward() | ToIsland.GetSafeNormal()) > 0.9999 && (Rail->GetForward() | -Out) > 0.98);
	// Turned back to 0 it lies along the train, its lip forward; across again at 1 (2026-11-25)
	Rail->AttachToActor(Train, FAttachmentTransformRules::KeepWorldTransform);
	Rail->SetTurn(0.f);
	TestTrue(TEXT("stowed along the train"), (Rail->GetForward() | Train->GetActorForwardVector()) > 0.9999);
	const FBox Cars = AEFPTrain::FlatcarLocal();
	const FVector StowedStart = Train->GetActorTransform().InverseTransformPosition(Rail->GetPadStart());
	AddInfo(FString::Printf(TEXT("cars x %.2f..%.2f m; stowed deck %.2f..%.2f m (y %.2f)"), Cars.Min.X / EFP::M, Cars.Max.X / EFP::M,
		StowedStart.X / EFP::M - AEFPLaunchRail::BehindStartM, StowedStart.X / EFP::M + AEFPLaunchRail::FlatLengthM + AEFPLaunchRail::CurveLengthM, StowedStart.Y / EFP::M));
	TestTrue(TEXT("stowed on the cars' centreline"), FMath::Abs(StowedStart.Y - Cars.GetCenter().Y) < 1.0);
	const double DeckBack = StowedStart.X - AEFPLaunchRail::BehindStartM * EFP::M;
	const double DeckFront = StowedStart.X + (AEFPLaunchRail::FlatLengthM + AEFPLaunchRail::CurveLengthM) * EFP::M;
	TestTrue(TEXT("stowed deck lies on the pair of cars"), DeckBack > Cars.Min.X && DeckFront < Cars.Max.X);
	TestNearlyEqual(TEXT("centred on them"), (float)((DeckBack + DeckFront) * 0.5 / EFP::M), (float)(Cars.GetCenter().X / EFP::M), 0.05f);
	Rail->SetTurn(1.f);
	TestTrue(TEXT("turned back to the island"), (Rail->GetForward() | ToIsland.GetSafeNormal()) > 0.9999);

	// Running on stars: two star rails under the wheels (one length per car since 2026-11-25: 2 x 3) and a spark round
	// each driving wheel's rims
	const TArray<TObjectPtr<AEFPSplineFx>>& Fx = Train->GetEffects();
	TestEqual(TEXT("effects"), Fx.Num(), 2 * AEFPTrain::NumCars + 8);
	for (const AEFPSplineFx* E : Fx)
	{
		if (!TestNotNull(TEXT("effect"), E)) continue;
		TestNotNull(TEXT("pack system loaded"), E->GetFx()->GetAsset());
		TestTrue(TEXT("running"), E->IsOn());
		TestTrue(TEXT("follows the train"), E->GetActorLocation().Equals(Train->GetActorLocation(), 1.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTrainSortie, "EFP.Train.SortieRunsOnTheMovingRail", TrainFlags)
bool FEFPTrainSortie::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	const FVector Anchor = W.Stage->GetActorLocation();
	AEFPTrain* Train = W.World->SpawnActor<AEFPTrain>();
	Train->SetOrbit(Anchor, T.TrainStartBearing);
	AEFPLaunchRail* Rail = W.World->SpawnActor<AEFPLaunchRail>();
	Rail->PlaceAtBearing(Anchor, Train->GetBearingDeg());
	Rail->AttachToActor(Train, FAttachmentTransformRules::KeepWorldTransform);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEFPPlayer* Trooper = W.World->SpawnActor<AEFPPlayer>(Rail->GetPadStart(), FRotator::ZeroRotator, P);
	Trooper->bDriveCamera = false;
	Trooper->AddTickPrerequisiteActor(Train);
	Trooper->SetCourse(Rail->BuildRidePath(), Anchor, Rail->GetRootComponent());
	Trooper->ResetToStart();
	Trooper->BeginReady();

	// Crouched on the rail start while the train carries it on
	const float Bearing0 = Train->GetBearingDeg();
	W.Step(0.6f);
	Trooper->PressGauge();
	W.Step(0.4f);
	if (!TestTrue(TEXT("gauge active"), Trooper->IsGaugeActive())) return false;
	TestTrue(TEXT("the train never stops"), Bearing0 - Train->GetBearingDeg() > 1.f);
	TestTrue(TEXT("stays on the moving rail start"), Trooper->GetFeet().Equals(Rail->GetPadStart(), 2.0));

	// The run: on the rail all the way (the rail's centreline, within a few cm), then off the lip toward the island
	Trooper->DebugPressGauge(0.95f);
	double WorstOff = 0.0;
	const bool bLaunched = W.StepUntil(4.f, [&]
	{
		if (Trooper->GetState() == EEFPPlayerState::Burst)
		{
			const FVector Local = Rail->GetActorTransform().InverseTransformPosition(Trooper->GetFeet());
			WorstOff = FMath::Max(WorstOff, FMath::Abs(Local.Y));
		}
		return Trooper->GetState() == EEFPPlayerState::Gliding;
	});
	if (!TestTrue(TEXT("leaves the lip"), bLaunched)) return false;
	AddInfo(FString::Printf(TEXT("worst off the rail's centreline while running: %.1f cm"), WorstOff));
	TestTrue(TEXT("runs on the rail"), WorstOff < 5.0);
	TestTrue(TEXT("launched at the lip as it is now"), Trooper->GetFeet().Equals(Rail->GetPadEnd(), 60.0));
	FVector ToIsland = Anchor - Trooper->GetFeet();
	ToIsland.Z = 0.0;
	TestTrue(TEXT("leaves toward the island centre"), (Trooper->GetHeading() | ToIsland.GetSafeNormal()) > 0.999);
	TestNearlyEqual(TEXT("launch speed as the spec (train speed not added)"), Trooper->GetForwardSpeedMS(),
		T.LaunchSpeeds[2] * FMath::Cos(FMath::DegreesToRadians(T.LaunchPitch)), 0.3f);
	return true;
}

// The presidential coach at the tail (the user's pack, 2026-11-29) and the lounge the character select uses.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTrainCarriage, "EFP.Train.ThePassengerCarriageIsTheLastCar", TrainFlags)
bool FEFPTrainCarriage::RunTest(const FString&)
{
	double FlatFront, FlatBack, Front, Back;
	AEFPTrain::CarSpan(2, FlatFront, FlatBack);
	AEFPTrain::CarSpan(AEFPTrain::NumCars - 1, Front, Back);
	TestTrue(TEXT("behind the flatcars, a coupler's gap off"), Front < FlatBack && FlatBack - Front < 100.0);
	TestTrue(TEXT("about 30 m long"), Front - Back > 3000.0 && Front - Back < 3100.0);
	FEFPTestWorld W;
	AEFPTrain* Train = W.World->SpawnActor<AEFPTrain>();
	const USceneComponent* Pivot = Train->GetCarPivot(AEFPTrain::NumCars - 1);
	if (!TestNotNull(TEXT("its pivot"), Pivot)) return false;
	// the pack's parts hang from it: its shell, its six wheelsets, the lounge's six yellow chairs
	FBox Shell(ForceInit);
	int32 Wheelsets = 0, Chairs = 0, Shown = 0;
	TArray<USceneComponent*> Kids;
	Pivot->GetChildrenComponents(true, Kids);
	for (const USceneComponent* K : Kids)
		if (const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(K); S && S->GetStaticMesh())
		{
			const FString Name = S->GetStaticMesh()->GetName();
			if (Name == TEXT("SM_White_Exterior")) Shell = S->Bounds.GetBox();
			if (Name == TEXT("SM_Wheel")) Wheelsets++;
			if (Name == TEXT("SM_Yellow_Chair")) { Chairs++; Shown += S->IsVisible() ? 1 : 0; }
		}
	if (!TestTrue(TEXT("its shell"), (bool)Shell.IsValid)) return false;
	TestEqual(TEXT("six wheelsets"), Wheelsets, 6);
	TestTrue(TEXT("six lounge chairs, all shown"), Chairs == 6 && Shown == 6);
	// the lounge's near side goes for the character select, and comes back
	Train->SetCoachLoungeFrontShown(false);
	Shown = 0;
	for (const USceneComponent* K : Kids)
		if (const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(K); S && S->GetStaticMesh() && S->GetStaticMesh()->GetName() == TEXT("SM_Yellow_Chair"))
			Shown += S->IsVisible() ? 1 : 0;
	TestEqual(TEXT("three chairs left for the select"), Shown, 3);
	Train->SetCoachLoungeFrontShown(true);
	// the shell's floor is about 1.2 m over the rail the train's wheels ride, and the lounge's seats are inside it
	const double Rail = Train->GetActorLocation().Z - AEFPTrain::RailBelowCm;
	TestTrue(FString::Printf(TEXT("stands on the rail level (shell from %.0f cm over it)"), Shell.Min.Z - Rail), Shell.Min.Z - Rail > 80.0 && Shell.Min.Z - Rail < 160.0);
	const FVector Seat = Pivot->GetComponentTransform().TransformPosition(
		FVector(FEFPCoachLounge::ChairX[0], FEFPCoachLounge::ChairY, FEFPCoachLounge::FloorZ + FEFPCoachLounge::SeatUp));
	TestTrue(TEXT("the lounge's seats inside the shell"), (bool)Shell.IsInside(Seat));
	return true;
}

#endif
