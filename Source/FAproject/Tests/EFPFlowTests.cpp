// The attempt flow and its camera (spec: 한 판 흐름, 카메라, 검증 기준 - 출격 연출). Run: Automation RunTests EFP.Flow

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Core/EFPAssets.h"
#include "Tests/EFPTestWorld.h"
#include "Game/EFPGameMode.h"
#include "Game/EFPCameraManager.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPLaunchRail.h"
#include "Train/EFPTrain.h"
#include "Stage/EFPStage.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPBlock.h"
#include "Stage/EFPStageData.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraSystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Core/EFPTimeSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags FlowFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** The real game mode running in a test world (its own stage replaces the test world's). */
	struct FEFPModeWorld : FEFPTestWorld
	{
		AEFPGameMode* Mode = nullptr;

		FEFPModeWorld()
		{
			Stage->ClearStage();
			Stage->Destroy();
			Mode = World->SpawnActor<AEFPGameMode>();
			Stage = Mode->GetStage();
			// (as 무대 류, the kick: each character keeps her own weapon since 2026-12-03 and character 0 is 할머니, the katana)
			Mode->PlayAs(EFPAssets::FindCharacter(TEXT("RyuPerf")));
			Mode->GetTrooper()->bDriveCamera = true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowFirstAttempt, "EFP.Flow.FirstAttemptObservesThenTheFullSortie", FlowFlags)
bool FEFPFlowFirstAttempt::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	TestEqual(TEXT("starts observing"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Observe);
	TestEqual(TEXT("close-up first"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::ObserveClose);
	M.SkipCinematic();
	TestEqual(TEXT("no skipping in the first 0.2 s"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Observe);
	W.Step(1.1f);
	TestEqual(TEXT("then high behind the rail"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Observe);
	const FEFPCameraPov High = AEFPCameraManager::ShotPov(EEFPShot::Observe, M);
	TestNearlyEqual(TEXT("observe camera 14 m over the rail"), (float)((High.Location.Z - M.GetRail()->GetPadStart().Z) / EFP::M), T.ObserveCameraHeight, 0.5f);

	// The deck lies along the train (lip toward the locomotive) until it turns, then points at the island (2026-11-25)
	AEFPLaunchRail* Rail = M.GetRail();
	const FVector TrainFwd = M.GetTrain()->GetActorForwardVector();
	TestTrue(TEXT("deck along the train while observing"), Rail->GetTurn() < 0.01f && (Rail->GetForward() | TrainFwd) > 0.999);
	TestTrue(TEXT("trooper on its start"), FVector::Dist2D(M.GetTrooper()->GetFeet(), Rail->GetPadStart()) < 30.0);
	M.SkipCinematic();
	TestTrue(TEXT("Space: the deck turns"), M.IsDeckTurning());
	TestEqual(TEXT("still the high shot to watch it"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Observe);
	W.Step(T.DeckTurnTime * 0.5f);
	TestTrue(TEXT("half way round"), Rail->GetTurn() > 0.3f && Rail->GetTurn() < 0.7f);
	TestTrue(TEXT("trooper rides it round"), FVector::Dist2D(M.GetTrooper()->GetFeet(), Rail->GetPadStart()) < 30.0);
	if (!TestTrue(TEXT("turned, then scouting"), W.StepUntil(T.DeckTurnTime + T.DeckTurnHold, [&] { return M.GetFlowState() == EEFPFlowState::Scout; }))) return false;
	FVector In = M.GetStage()->GetActorLocation() - Rail->GetPadStart();
	In.Z = 0.0;
	TestTrue(TEXT("deck points at the island"), Rail->GetTurn() > 0.999f && (Rail->GetForward() | In.GetSafeNormal()) > 0.9999);
	TestEqual(TEXT("the long lens from the train"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Scout);
	W.Step(0.3f);
	M.ConfirmSortie();
	TestEqual(TEXT("Space: the cut"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Sortie);
	TestTrue(TEXT("first attempt: the full cut"), M.IsFullSortie());
	W.Step(0.5f);
	TestEqual(TEXT("wide train shot"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::SortieWide);
	const FEFPCameraPov Wide = AEFPCameraManager::ShotPov(EEFPShot::SortieWide, M);
	TestNearlyEqual(TEXT("wide shot 45°"), Wide.Fov, 45.f, 0.01f);
	W.Step(1.5f);
	TestEqual(TEXT("then the rail shot"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::SortieRail);
	TestEqual(TEXT("the trooper waits on the rail"), (int32)M.GetTrooper()->GetState(), (int32)EEFPPlayerState::Idle);
	if (!TestTrue(TEXT("3.5 s, then the gauge"), W.StepUntil(1.6f, [&] { return M.GetFlowState() == EEFPFlowState::Ready; }))) return false;
	TestEqual(TEXT("ready on the rail"), (int32)M.GetTrooper()->GetState(), (int32)EEFPPlayerState::Ready);
	TestTrue(TEXT("gathering power at once (the sortie was the confirm)"), M.GetTrooper()->IsGaugeActive());
	TestEqual(TEXT("run camera"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Run);
	W.Step(0.2f);
	// (2026-12-03, the user: a sound with the gauge's swing) its tone is up while it swings, gone once judged
	TestTrue(FString::Printf(TEXT("the gauge's tone sounds (%.2f)"), M.GetTrooper()->GetGaugeHumLevel()), M.GetTrooper()->GetGaugeHumLevel() > 0.5f);

	M.GetTrooper()->DebugPressGauge(0.95f);
	TestTrue(TEXT("judgement pops up"), M.GetPopups().Num() > 0 && M.GetPopups().Last().Text == TEXT("PERFECT!"));
	W.Step(0.3f);
	TestEqual(TEXT("...and stops at the judgement"), M.GetTrooper()->GetGaugeHumLevel(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowRetry, "EFP.Flow.RetryReachesTheGaugeWithin1_5s", FlowFlags)
bool FEFPFlowRetry::RunTest(const FString&)
{
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	W.Step(0.5f);
	M.RestartStage();
	TestEqual(TEXT("R: straight to scouting (no observe)"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	M.ConfirmSortie();
	TestEqual(TEXT("the Space that came with R doesn't sortie (0.2 s)"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	W.Step(0.25f);
	M.ConfirmSortie();
	TestFalse(TEXT("the short cut"), M.IsFullSortie());
	TestEqual(TEXT("rail shot only"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::SortieRail);
	TestTrue(TEXT("gauge within 1.5 s of the sortie"), W.StepUntil(1.5f, [&] { return M.GetTrooper()->IsGaugeActive(); }));

	// Skipping: any key after 0.15 s ends the cut at once
	M.RestartStage();
	W.Step(0.25f);
	M.ConfirmSortie();
	W.Step(0.2f);
	M.SkipCinematic();
	TestEqual(TEXT("skipped to the gauge"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Ready);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowWeaponSelect, "EFP.Flow.EachCharacterKeepsHerOwnWeapon", FlowFlags)
bool FEFPFlowWeaponSelect::RunTest(const FString&)
{
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	// Each character her own weapon (the user, 2026-12-03: 무대 류 the kick, 할머니 the katana): nothing to toggle
	W.StepUntil(4.5f, [&] { return M.GetFlowState() != EEFPFlowState::Observe; }); // (2 s look, the deck turning, a beat)
	TestEqual(TEXT("1-1 scouts"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	TestEqual(TEXT("무대 류: the kick in hand"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Kick);
	TestFalse(TEXT("nothing to pick"), M.CanPickWeapon() || M.HasWeaponSelect());
	M.ChooseWeapon(EEFPWeapon::Katana);
	M.CycleWeapon(1);
	TestEqual(TEXT("the katana can't be taken up"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Kick);
	W.Step(0.3f);
	M.ConfirmSortie();
	TestEqual(TEXT("Space sorties with the kick"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Sortie);
	TestEqual(TEXT("...the kick"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Kick);

	// 할머니: the katana, from the start and on the next stage
	M.PlayAs(EFPAssets::FindCharacter(TEXT("Grandma")));
	M.LoadStage(5);
	W.StepUntil(4.5f, [&] { return M.GetFlowState() != EEFPFlowState::Observe; }); // (2 s look, the deck turning, a beat)
	TestEqual(TEXT("1-6 scouts"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	TestTrue(TEXT("only the katana"), M.GetRun().Has(EEFPWeapon::Katana) && !M.GetRun().Has(EEFPWeapon::Kick));
	TestEqual(TEXT("할머니: the katana in hand"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Katana);
	TestEqual(TEXT("and picked"), (int32)M.GetPickedWeapon(), (int32)EEFPWeapon::Katana);
	M.CycleWeapon(-1);
	TestEqual(TEXT("Q changes nothing"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Katana);
	W.Step(0.3f);
	M.ConfirmSortie();
	TestEqual(TEXT("Space sorties with it"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Sortie);
	TestEqual(TEXT("...the katana"), (int32)M.GetTrooper()->GetWeapon(), (int32)EEFPWeapon::Katana);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowSounds, "EFP.Flow.TheSeaUnderTheStageAndTheTrainWhileItRuns", FlowFlags)
bool FEFPFlowSounds::RunTest(const FString&)
{
	// (2026-12-03, the user: the sea for stage 1, the train heard while it moves)
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	W.StepUntil(4.5f, [&] { return M.GetFlowState() == EEFPFlowState::Scout; });
	W.Step(1.f);
	TestTrue(FString::Printf(TEXT("the sea up on 1-1 (%.2f)"), M.GetSeaLevel()), M.GetSeaLevel() > 0.9f);
	TestTrue(FString::Printf(TEXT("the train running while it goes round (%.2f)"), M.GetTrain()->GetRunningSoundLevel()), M.GetTrain()->GetRunningSoundLevel() > 0.5f);
	W.Step(0.3f);
	M.ConfirmSortie();
	if (!TestTrue(TEXT("on the rail"), W.StepUntil(5.f, [&] { return M.GetFlowState() == EEFPFlowState::Ready; }))) return false;
	W.Step(3.f);
	TestTrue(FString::Printf(TEXT("quiet once it hovers (%.2f)"), M.GetTrain()->GetRunningSoundLevel()), M.GetTrain()->GetRunningSoundLevel() < 0.15f);
	TestTrue(TEXT("the sea still there"), M.GetSeaLevel() > 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowScoutShot, "EFP.Flow.ScoutLooksFromTheTrainAtTheStructure", FlowFlags)
bool FEFPFlowScoutShot::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	M.RestartStage();
	W.Step(0.1f);
	double TanX, TanY;
	AEFPCameraManager::ScreenTangents(T.ScoutFov, TanX, TanY);
	auto Screen = [&](const FEFPCameraPov& Pov, const FVector& P)
	{
		const FVector L = Pov.Rotation.UnrotateVector(P - Pov.Location);
		return FVector(L.Y / L.X / TanX, L.Z / L.X / TanY, L.X);
	};
	const FVector Look = M.GetStage()->GetActorLocation() + FVector(0, 0, 2.5 * EFP::M);
	FVector FirstFrom = FVector::ZeroVector;
	for (int32 Round = 0; Round < 2; Round++)
	{
		// (and again after the train has gone on round: the same picture from elsewhere)
		const FEFPCameraPov A = AEFPCameraManager::ShotPov(EEFPShot::Scout, M);
		TestNearlyEqual(TEXT("a long lens"), A.Fov, T.ScoutFov, 0.01f);
		const FVector S = Screen(A, Look);
		TestNearlyEqual(TEXT("the structure where tuned (across)"), (float)S.X, (float)T.ScoutStructureScreen.X, 0.03f);
		TestNearlyEqual(TEXT("the structure where tuned (up)"), (float)S.Y, (float)T.ScoutStructureScreen.Y, 0.03f);
		// The trooper low on the left: his chest
		const FVector Chest = M.GetTrooper()->GetBodyCenter() + FVector(0, 0, 0.25 * EFP::M);
		const FVector C = Screen(A, Chest);
		TestTrue(TEXT("in front"), C.Z > 0.0);
		TestNearlyEqual(TEXT("chest where tuned (across)"), (float)C.X, (float)T.ScoutTrooperScreen.X, 0.03f);
		TestNearlyEqual(TEXT("chest where tuned (up)"), (float)C.Y, (float)T.ScoutTrooperScreen.Y, 0.03f);
		TestTrue(TEXT("his feet on screen"), Screen(A, M.GetTrooper()->GetFeet()).Y > -0.97);
		TestNearlyEqual(TEXT("22 m back"), (float)((Chest - A.Location).Size() / EFP::M), T.ScoutCameraDistance, 0.5f);
		// He stands out past the flatcar: the line to the structure passes over the car and beside the deck.
		const FTransform TrainXf = M.GetTrain()->GetActorTransform();
		const FBox Car = AEFPTrain::FlatcarLocal();
		double Lowest = UE_BIG_NUMBER;
		for (double U = 0.0; U <= 1.0; U += 0.001)
		{
			const FVector Lc = TrainXf.InverseTransformPosition(FMath::Lerp(A.Location, Look, U));
			if (Lc.X > Car.Min.X && Lc.X < Car.Max.X && Lc.Y > Car.Min.Y && Lc.Y < Car.Max.Y) Lowest = FMath::Min(Lowest, Lc.Z - Car.Max.Z);
		}
		AddInfo(FString::Printf(TEXT("line to the structure over the flatcar: lowest %.2f m above its deck"), Lowest < UE_BIG_NUMBER ? Lowest / EFP::M : -1.0));
		TestTrue(TEXT("the line clears the flatcar"), Lowest > 0.25 * EFP::M);
		bool bDeck = false;
		TArray<UStaticMeshComponent*> Pieces;
		M.GetRail()->GetComponents(Pieces);
		for (UStaticMeshComponent* Pc : Pieces)
		{
			FHitResult Hit;
			bDeck |= Pc->LineTraceComponent(Hit, A.Location, Look, FCollisionQueryParams(SCENE_QUERY_STAT(EFPScoutTest), false));
		}
		TestFalse(TEXT("the line misses the deck"), bDeck);
		if (Round == 0)
		{
			FirstFrom = A.Location;
			W.Step(2.f);
		}
		else TestTrue(TEXT("seen from elsewhere now (the train went round)"), !A.Location.Equals(FirstFrom, 100.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowSummary, "EFP.Flow.AMissShowsTheSummaryThenScoutsAgain", FlowFlags)
bool FEFPFlowSummary::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	M.RestartStage();
	// A kick into the sea far off the island: nothing hit, the attempt is spent
	M.GetTrooper()->DebugKickFrom(M.GetStage()->GetActorLocation() + FVector(-150.0 * EFP::M, 0, 10.0 * EFP::M), FVector(0, 1, -0.2).GetSafeNormal(), EGaugeGrade::Normal, 1.f);
	if (!TestTrue(TEXT("watching, then the summary"), W.StepUntil(T.KickMaxDuration + T.SettleTimeout + 2.f, [&] { return M.GetFlowState() == EEFPFlowState::Summary; }))) return false;
	TestEqual(TEXT("one attempt spent"), M.GetAttemptsLeft(), T.SoloAttempts - 1);
	TestEqual(TEXT("every target left is on the map"), M.GetTargetViews().Num(), M.GetStage()->RemainingTargets());
	TestEqual(TEXT("over the watch shot"), (int32)AEFPCameraManager::PickShot(M), (int32)EEFPShot::Watch);
	// It waits for Space now (2026-11-25), A / D swinging the hovering train round meanwhile.
	const float Entered = M.GetTrain()->GetBearingDeg();
	W.Step(2.f);
	TestEqual(TEXT("the summary waits"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Summary);
	const float Before = M.GetTrain()->GetBearingDeg();
	TestNearlyEqual(TEXT("the train holds still on its own"), FMath::FindDeltaAngleDegrees(Entered, Before), 0.f, 0.01f);
	for (int32 i = 0; i < 25; i++) M.TurnTrain(-1.f, 0.02f); // A held 0.5 s
	const float Turned = FMath::FindDeltaAngleDegrees(Before, M.GetTrain()->GetBearingDeg());
	TestNearlyEqual(TEXT("A swings it clockwise on the map, fast"), Turned, T.SummaryTurnRate * 0.5f, 0.5f);
	const float Decided = M.GetTrain()->GetBearingDeg();
	M.SkipCinematic(); // Space: decided
	TestEqual(TEXT("then scouting again (no observe)"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	TestFalse(TEXT("the short cut next"), M.IsFullSortie());
	W.Step(1.f);
	TestNearlyEqual(TEXT("the train holds at the decided bearing"), FMath::FindDeltaAngleDegrees(Decided, M.GetTrain()->GetBearingDeg()), 0.f, 0.01f);
	M.TurnTrain(1.f, 0.5f);
	TestNearlyEqual(TEXT("A / D do nothing to it while scouting"), FMath::FindDeltaAngleDegrees(Decided, M.GetTrain()->GetBearingDeg()), 0.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowExposure, "EFP.Flow.TheMapKnowsWhereEachTargetShowsFrom", FlowFlags)
bool FEFPFlowExposure::RunTest(const FString&)
{
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	M.RestartStage();
	W.Step(0.1f);
	M.RefreshTargetViews();
	const TArray<FEFPTargetView>& Views = M.GetTargetViews();
	TestTrue(TEXT("1-1 has targets on the map"), Views.Num() > 0);
	// 1-1's targets stand on top of the structure: each shows from the front, and from most of the way round.
	const int32 Front = AEFPGameMode::SectorOf(180.f);
	// (2026-11-26: but for the guard on the watchtower behind it, whom the hideout hides from the front)
	int32 Behind = 0;
	for (const FEFPTargetView& V : Views)
	{
		if (V.Target.IsValid() && V.Target->GetActorNameOrLabel() == TEXT("Target_Back")) { Behind++; continue; }
		TestTrue(TEXT("seen from the front"), (V.ExposedMask & (1u << Front)) != 0);
		TestTrue(TEXT("shows through walls"), V.Target.IsValid() && V.Target->ShowsThroughWalls());
	}
	TestEqual(TEXT("bearing 0 is sector 0"), AEFPGameMode::SectorOf(0.f), 0);
	TestEqual(TEXT("-7° rounds to sector 0"), AEFPGameMode::SectorOf(-7.f), 0);
	TestEqual(TEXT("352° is sector 23"), AEFPGameMode::SectorOf(352.f), 23);
	TestTrue(TEXT("the count from the front"), M.ExposedCount(Front) >= Views.Num() - Behind);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowBossTurns, "EFP.Flow.BossTurnsToTheTrainThenHoldsFromTheSortie", FlowFlags)
bool FEFPFlowBossTurns::RunTest(const FString&)
{
	// 1-5 (v2; the Demon Bull from 2026-11-25): the boss turns slowly to face the train while scouting - its head and
	// its club with it - and holds still from the sortie on; the map's views follow it.
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	M.LoadStage(4, true); // straight to scouting
	W.Step(0.1f);
	AEFPStage* St = M.GetStage();
	if (!TestTrue(TEXT("1-5 turns to face the sortie"), St->TurnsToFace())) return false;
	TestFalse(TEXT("1-1 does not"), EFPStages::Get(0).bFacesSortie);
	TestNearlyEqual(TEXT("faces the front at the start"), St->GetFacingDeg(), 0.f, 0.5f);
	auto Find = [St](const TCHAR* Label) -> AActor*
	{
		for (AEFPDamageableBody* B : St->GetBodies())
			if (B && B->GetActorNameOrLabel() == Label) return B;
		return nullptr;
	};
	AActor* Chest = Find(TEXT("WeakPoint_Head"));
	const AEFPBlock* Plate = Cast<AEFPBlock>(Find(TEXT("Club")));
	if (!TestNotNull(TEXT("head weak point"), Chest) || !TestNotNull(TEXT("club"), Plate)) return false;

	// The train put round to the +X side (yaw 90: the doc's 90°); it goes on round from there at about 5.5°/s.
	M.GetTrain()->SetOrbit(St->GetActorLocation(), 90.f);
	W.Step(9.f);
	const float Want = AEFPStage::DocBearingOfYaw(M.GetTrain()->GetBearingDeg());
	TestTrue(FString::Printf(TEXT("turned to the train (%.1f°, the train %.1f°)"), St->GetFacingDeg(), Want),
		FMath::Abs(FMath::FindDeltaAngleDegrees(St->GetFacingDeg(), Want)) < 1.f);
	const FVector Anchor = St->GetActorLocation();
	const FVector Out = FRotator(0.f, M.GetTrain()->GetBearingDeg(), 0.f).Vector();
	TestTrue(TEXT("the head is towards the train"), ((Chest->GetActorLocation() - Anchor).GetSafeNormal2D() | Out) > 0.98);
	TestTrue(TEXT("its club in front of it"), ((Plate->GetMoverOrigin() - Anchor) | Out) > ((Chest->GetActorLocation() - Anchor) | Out) + 100.0);
	TestTrue(TEXT("the club swings across the line to the train"), FMath::Abs(Plate->GetMoverAxis() | Out) < 0.05);
	// (the club can be right before the face at the moment the views are worked out: within a swing it shows)
	bool bSeen = false;
	for (int32 I = 0; I < 10 && !bSeen; I++)
	{
		bSeen = M.ExposedCount(AEFPGameMode::SectorOf(M.GetTrain()->GetBearingDeg())) >= 1;
		if (!bSeen) W.Step(0.5f);
	}
	TestTrue(TEXT("the map still sees the head from the train's side"), bSeen);

	// From the sortie on it holds still, wherever the train eases to.
	M.ConfirmSortie();
	const float Held = St->GetFacingDeg();
	W.Step(3.f);
	TestNearlyEqual(TEXT("held from the sortie on"), St->GetFacingDeg(), Held, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowTrainStops, "EFP.Flow.TrainStopsWhenTheTrooperGathersPower", FlowFlags)
bool FEFPFlowTrainStops::RunTest(const FString&)
{
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	W.Step(0.5f);
	M.RestartStage();
	TestEqual(TEXT("scouting"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Scout);
	AEFPTrain* Train = M.GetTrain();
	const float B0 = Train->GetBearingDeg();
	W.Step(0.5f);
	TestTrue(TEXT("going round while the spot is picked"), FMath::Abs(Train->GetBearingDeg() - B0) > 0.5f);
	M.ConfirmSortie();
	W.Step(FEFPTuning::Get().TrainStopTime + 0.05f);
	TestEqual(TEXT("stopped at the sortie"), Train->GetOrbitScale(), 0.f);
	const float B1 = Train->GetBearingDeg();
	const FVector Feet = M.GetTrooper()->GetFeet();
	if (!TestTrue(TEXT("gathering power"), W.StepUntil(1.5f, [&] { return M.GetTrooper()->IsGaugeActive(); }))) return false;
	W.Step(1.f);
	TestEqual(TEXT("stays put"), Train->GetBearingDeg(), B1);
	TestTrue(TEXT("the trooper with it"), M.GetTrooper()->GetFeet().Equals(Feet, 1.0));
	// The next attempt goes round again
	M.RestartStage();
	W.Step(FEFPTuning::Get().TrainStopTime + 0.1f);
	TestEqual(TEXT("round again"), Train->GetOrbitScale(), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowPreloadsFx, "EFP.Flow.EffectsAreLoadedAtTheStart", FlowFlags)
bool FEFPFlowPreloadsFx::RunTest(const FString&)
{
	FEFPModeWorld W;
	const TArray<TObjectPtr<UNiagaraSystem>>& Fx = W.Mode->GetPreloadedFx();
	TestEqual(TEXT("all six loaded and held"), Fx.Num(), 6);
	const FString Blast = FEFPTuning::Get().KickBlastSystem;
	TestTrue(TEXT("the kick blast among them"), Fx.ContainsByPredicate([&](const UNiagaraSystem* S) { return S && Blast.Contains(S->GetName()); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowBlends, "EFP.Flow.ShotsBlendAsTheSpecSays", FlowFlags)
bool FEFPFlowBlends::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	TestEqual(TEXT("close-up is a cut"), AEFPCameraManager::BlendInto(EEFPShot::ObserveClose, EEFPShot::Watch), 0.f);
	TestEqual(TEXT("observe 0.5 s"), AEFPCameraManager::BlendInto(EEFPShot::Observe, EEFPShot::ObserveClose), T.BlendObserve);
	TestEqual(TEXT("wide shot is a cut"), AEFPCameraManager::BlendInto(EEFPShot::SortieWide, EEFPShot::Observe), 0.f);
	TestEqual(TEXT("rail shot 0.6 s from the wide shot"), AEFPCameraManager::BlendInto(EEFPShot::SortieRail, EEFPShot::SortieWide), T.SortieRailBlend);
	TestEqual(TEXT("run 0.3 s"), AEFPCameraManager::BlendInto(EEFPShot::Run, EEFPShot::SortieRail), 0.3f);
	TestEqual(TEXT("glide 0.3 s"), AEFPCameraManager::BlendInto(EEFPShot::Glide, EEFPShot::Run), 0.3f);
	TestEqual(TEXT("attack 0.15 s"), AEFPCameraManager::BlendInto(EEFPShot::Attack, EEFPShot::Glide), 0.15f);
	TestEqual(TEXT("watch 0.5 s"), AEFPCameraManager::BlendInto(EEFPShot::Watch, EEFPShot::Attack), 0.5f);
	TestEqual(TEXT("last kill 0.5 s"), AEFPCameraManager::BlendInto(EEFPShot::LastKill, EEFPShot::Watch), 0.5f);
	return true;
}

// A kill is a beat of its own (2026-11-26): its points show over where the villain stood, the world holds a moment
// (one beat for kills that come together), and the last one holds longer before its slow motion. The screen shake
// setting goes round full -> half -> off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlowKillBeat, "EFP.Flow.AKillHoldsABeatAndShowsItsPoints", FlowFlags)
bool FEFPFlowKillBeat::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPModeWorld W;
	AEFPGameMode& M = *W.Mode;
	W.Step(0.6f);
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
	TArray<AEFPTarget*> Targets;
	for (AEFPDamageableBody* B : W.Stage->GetBodies())
		if (AEFPTarget* Tg = Cast<AEFPTarget>(B); Tg && !Tg->IsBroken()) Targets.Add(Tg);
	if (!TestNotNull(TEXT("time"), Time) || !TestTrue(TEXT("1-1 has three villains or more"), Targets.Num() >= 3)) return false;

	const FVector Stood = Targets[0]->GetActorLocation();
	Targets[0]->ApplyDamage(1e6f, FVector::ForwardVector);
	if (!TestEqual(TEXT("its points pop"), M.GetKillPops().Num(), 1)) return false;
	TestTrue(TEXT("the coins it pays"), M.GetKillPops()[0].Points > 0 && M.GetKillPops()[0].Points <= M.GetRun().StageKillCoins);
	TestTrue(TEXT("over where it stood"), FVector::Dist2D(M.GetKillPops()[0].Where, Stood) < 1.0 && M.GetKillPops()[0].Where.Z > Stood.Z);
	TestTrue(TEXT("the world holds a beat"), W.World->IsPaused() && M.GetKillStops() == 1);
	float Held = 0.f;
	while (W.World->IsPaused() && Held < 1.f) { W.Frame(); Held += 0.02f; }
	TestNearlyEqual(TEXT("about KillHitstop"), Held, T.KillHitstop, 0.021f);

	// One right after it: its points, but no second stop so soon
	Targets[1]->ApplyDamage(1e6f, FVector::ForwardVector);
	TestEqual(TEXT("its points too"), M.GetKillPops().Num(), 2);
	TestTrue(TEXT("no stutter: one beat for kills together"), !W.World->IsPaused() && M.GetKillStops() == 1);

	// The rest, and the last of them: held longer, then the slow motion
	for (int32 I = 2; I < Targets.Num(); I++) Targets[I]->ApplyDamage(1e6f, FVector::ForwardVector);
	TestEqual(TEXT("the last one down: finishing"), (int32)M.GetFlowState(), (int32)EEFPFlowState::Finishing);
	TestTrue(TEXT("held, with the slow motion behind it"), W.World->IsPaused() && Time->IsSlowmoActive());
	Held = 0.f;
	while (W.World->IsPaused() && Held < 1.f) { W.Frame(); Held += 0.02f; }
	TestNearlyEqual(TEXT("about LastKillHitstop"), Held, T.LastKillHitstop, 0.021f);
	TestTrue(TEXT("the slow motion still to come"), Time->IsSlowmoActive());

	TestEqual(TEXT("shake: full to start with"), M.GetShakeLevel(), 2);
	M.CycleShake();
	TestTrue(TEXT("H: half"), M.GetShakeLevel() == 1 && FMath::IsNearlyEqual(Time->ViewShakeScale, 0.5f));
	M.CycleShake();
	TestTrue(TEXT("H: off"), M.GetShakeLevel() == 0 && Time->ViewShakeScale == 0.f);
	M.CycleShake();
	TestTrue(TEXT("H: full again"), M.GetShakeLevel() == 2 && Time->ViewShakeScale == 1.f);
	return true;
}

#endif
