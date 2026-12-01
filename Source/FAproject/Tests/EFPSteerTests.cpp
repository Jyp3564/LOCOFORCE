// The 2026-11-21 spec changes: steering a dash (돌진 중 미세 조향), the momentum by grade instead of the power on screen
// (킥 연출), and the work zone dimmed while briefing and scouting (지역 배경).
// Run: Automation RunTests EFP.Rules.DashSteer / EFP.Player.Momentum / EFP.Player.DashSteer / EFP.Flow.ZoneDim

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Game/EFPGameMode.h"
#include "Player/EFPDashSteer.h"
#include "Player/EFPLaunchRail.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKickComponent.h"
#include "Player/EFPKatanaComponent.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "NiagaraComponent.h"
#include "Components/SkeletalMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags SteerFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Stage + rail at the front bearing + trooper on it (as EFPPlayerTests' world). */
	struct FEFPSteerWorld : FEFPTestWorld
	{
		AEFPLaunchRail* Rail = nullptr;
		AEFPPlayer* Trooper = nullptr;

		explicit FEFPSteerWorld(int32 StageIndex)
		{
			Stage->BuildStage(StageIndex);
			Rail = World->SpawnActor<AEFPLaunchRail>();
			Rail->PlaceAtBearing(Stage->GetActorLocation(), 180.f);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Trooper = World->SpawnActor<AEFPPlayer>(Rail->GetPadStart(), FRotator::ZeroRotator, P);
			Trooper->bDriveCamera = false;
			Trooper->SetCourse(Rail->BuildRidePath(), Stage->GetActorLocation());
			Trooper->ResetToStart();
		}
	};

	float SteerAngleDeg(const FVector& A, const FVector& B)
	{
		return (float)FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1.0, 1.0)));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDashSteerRules, "EFP.Rules.DashSteer", SteerFlags)
bool FEFPDashSteerRules::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	const float Dt = 0.02f;
	const FVector Start = FVector(1, 0.2, -0.5).GetSafeNormal();
	auto Run = [&](FEFPDashSteer& S, const FVector2D& In, float Seconds)
	{
		for (float t = 0.f; t < Seconds - 1e-4f; t += Dt) S.Step(In, Dt);
	};

	// Nothing pressed: dead straight, bit for bit (the solve tests' kicks).
	{
		FEFPDashSteer S;
		S.Begin(Start, FVector2D::ZeroVector);
		Run(S, FVector2D::ZeroVector, 2.f);
		TestTrue(TEXT("no input: exactly the start"), S.Direction() == Start);
	}
	// D held: eased in over 0.1 s, then 5°/s, up to 3° right; let go it stays there.
	{
		FEFPDashSteer S;
		S.Begin(Start, FVector2D::ZeroVector);
		Run(S, FVector2D(1, 0), T.DashSteerRampTime);
		const float Ramped = S.YawDeg;
		TestTrue(FString::Printf(TEXT("eased in: %.3f° after the ramp (a full rate would be %.2f)"), Ramped, T.DashSteerRate * T.DashSteerRampTime),
			Ramped > 0.f && Ramped < T.DashSteerRate * T.DashSteerRampTime * 0.75f);
		Run(S, FVector2D(1, 0), 0.2f);
		TestNearlyEqual(TEXT("5°/s once ramped"), (S.YawDeg - Ramped) / 0.2f, T.DashSteerRate, 0.05f);
		Run(S, FVector2D(1, 0), 2.f);
		TestNearlyEqual(TEXT("at most 3° right"), S.YawDeg, T.DashSteerMaxYaw, 1e-4f);
		const FVector Held = S.Direction();
		TestTrue(TEXT("to the right (+yaw)"), (FVector::CrossProduct(Start, Held) | FVector::UpVector) > 0.0);
		Run(S, FVector2D::ZeroVector, 1.f);
		TestTrue(TEXT("let go: kept, not back"), S.Direction().Equals(Held, 1e-6));
		// (a yaw turn: 3° about the vertical, so less than 3° of arc on a pitched start)
		TestNearlyEqual(TEXT("the turn is 3° of yaw off the start"), (float)FMath::FindDeltaAngleDegrees(Start.Rotation().Yaw, Held.Rotation().Yaw), T.DashSteerMaxYaw, 0.05f);
		Run(S, FVector2D(-1, 0), 4.f);
		TestNearlyEqual(TEXT("A: back across to 3° left"), S.YawDeg, -T.DashSteerMaxYaw, 1e-4f);
	}
	// W up, S down (WASD, the user 2026-11-22): at most 3° each way.
	{
		FEFPDashSteer S;
		S.Begin(Start, FVector2D::ZeroVector);
		Run(S, FVector2D(0, 1), 2.f);
		TestNearlyEqual(TEXT("W: at most 3° up"), S.PitchDeg, T.DashSteerMaxUp, 1e-4f);
		TestTrue(TEXT("W: it points higher"), S.Direction().Z > Start.Z);
		TestNearlyEqual(TEXT("W: pitch 3° over the start's"), (float)(S.Direction().Rotation().Pitch - Start.Rotation().Pitch), T.DashSteerMaxUp, 0.01f);
		Run(S, FVector2D::ZeroVector, 0.5f);
		TestNearlyEqual(TEXT("let go: kept"), S.PitchDeg, T.DashSteerMaxUp, 1e-4f);
		Run(S, FVector2D(0, -1), 4.f);
		TestNearlyEqual(TEXT("S: back across to 3° down"), S.PitchDeg, -T.DashSteerMaxDown, 1e-4f);
		TestTrue(TEXT("S: it points lower"), S.Direction().Z < Start.Z);
		TestNearlyEqual(TEXT("S: pitch 3° under the start's"), (float)(Start.Rotation().Pitch - S.Direction().Rotation().Pitch), T.DashSteerMaxDown, 0.01f);
	}
	// A key held when the dash starts (the glide's W dive) counts only once pressed again.
	{
		FEFPDashSteer S;
		S.Begin(Start, FVector2D(-1, 1));
		Run(S, FVector2D(-1, 1), 1.f);
		TestTrue(TEXT("held from the glide: nothing"), S.Direction() == Start);
		Run(S, FVector2D::ZeroVector, 0.1f);
		Run(S, FVector2D(-1, 1), 1.f);
		TestTrue(TEXT("pressed again: it turns left and up"), S.YawDeg < -0.5f && S.PitchDeg > 0.5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDashSteerInPlay, "EFP.Player.DashSteerBendsTheKickAndTheCharge", SteerFlags)
bool FEFPDashSteerInPlay::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	// A kick sideways over the sea, clear of the structure and the rail: D held a second turns it 3° right and no more; the power is
	// the start's.
	{
		FEFPSteerWorld W(0);
		const FVector Center = W.Stage->GetActorLocation() + FVector(-120.0, 0.0, 60.0) * EFP::M;
		const FVector Out = FVector(0, 1, 0.05).GetSafeNormal(); // (sideways past the island, clear of everything)
		W.Trooper->DebugKickFrom(Center, Out, EGaugeGrade::Normal, 1.f);
		const float Power = W.Trooper->GetKick()->GetInitialPower();
		W.Frame();
		TestTrue(TEXT("no key: straight"), W.Trooper->GetKick()->GetDirection().Equals(Out, 1e-6));
		W.Trooper->SetSteer(FVector2D(1, 0));
		W.Step(1.f);
		const FVector D = W.Trooper->GetKick()->GetDirection();
		TestNearlyEqual(TEXT("3° off its line"), SteerAngleDeg(D, Out), T.DashSteerMaxYaw, 0.2f);
		TestTrue(TEXT("to the right"), (FVector::CrossProduct(Out, D) | FVector::UpVector) > 0.0);
		TestTrue(TEXT("the camera's line is the kick's now"), W.Trooper->GetAttackDirection().Equals(D, 1e-6));
		TestEqual(TEXT("power untouched"), W.Trooper->GetKick()->GetInitialPower(), Power);
	}
	// The katana's charge the same, and the cut lies along the way it goes then.
	{
		FEFPSteerWorld W(0);
		const FVector Center = W.Stage->GetActorLocation() + FVector(-120.0, 0.0, 60.0) * EFP::M;
		const FVector Out = FVector(0, 1, 0.05).GetSafeNormal(); // (sideways past the island, clear of everything)
		W.Trooper->DebugChargeFrom(Center, Out, EGaugeGrade::Normal);
		W.Trooper->SetSteer(FVector2D(0, -1)); // S: down
		W.Step(1.f);
		const FVector D = W.Trooper->GetKatana()->GetDirection();
		TestNearlyEqual(TEXT("S: charge 3° down"), SteerAngleDeg(D, Out), T.DashSteerMaxDown, 0.2f);
		TestTrue(TEXT("down"), D.Z < Out.Z);
		W.Trooper->DebugCutNow();
		W.Frame();
		TestTrue(TEXT("the cut along the steered way"), W.Trooper->GetKatana()->GetDirection().Equals(D, 1e-4));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPMomentumByGrade, "EFP.Player.MomentumShowsTheGrade", SteerFlags)
bool FEFPMomentumByGrade::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	for (const FLinearColor& C : { T.KickColour, T.KatanaColour })
	{
		// Not the supports' gold, the grunts' green or the drums' red: blue or orange-red with a weak green
		const bool bYellowish = C.R > 0.6f && C.G > 0.6f && C.B < 0.4f;
		const bool bGreenish = C.G > C.R && C.G > C.B;
		const bool bRed = C.R > 0.7f && C.G < 0.3f && C.B < 0.3f;
		TestFalse(TEXT("no yellow, green or red"), bYellowish || bGreenish || bRed);
	}

	const EGaugeGrade Grades[] = { EGaugeGrade::Normal, EGaugeGrade::Good, EGaugeGrade::Perfect };
	for (int32 G = 0; G < 3; G++)
	{
		FEFPSteerWorld W(0);
		const FVector Center = W.Stage->GetActorLocation() + FVector(-60.0, 0.0, 40.0) * EFP::M;
		W.Trooper->DebugKickFrom(Center, FVector(1, 0, -0.6), Grades[G], 1.f);
		W.Frame();
		W.Frame();
		TestEqual(*FString::Printf(TEXT("grade %d: streaks in the kick (none, the hands, the hands and feet)"), G), W.Trooper->GetVaporLinesRunning(), G * 2);
		TestEqual(*FString::Printf(TEXT("grade %d: a sonic-boom ring only at Perfect's kick"), G), W.Trooper->GetSonicBoomRings(), G == 2 ? 1 : 0);
		TestTrue(TEXT("every attack starts with its burst"), W.Trooper->HasSonicBoomed());
	}

	// The burst off the rail: Good one shock ring, Perfect the sonic boom, Normal none.
	for (int32 G = 0; G < 3; G++)
	{
		FEFPSteerWorld W(0);
		W.Trooper->BeginReady();
		W.Trooper->DebugPressGauge(G == 0 ? 0.f : G == 1 ? 0.8f : 0.95f);
		W.StepUntil(0.5f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Burst; });
		W.Frame();
		TestEqual(*FString::Printf(TEXT("grade %d burst: shock rings"), G), W.Trooper->GetShockRings(), G == 1 ? 1 : 0);
		TestEqual(*FString::Printf(TEXT("grade %d burst: sonic booms"), G), W.Trooper->GetSonicBoomRings(), G == 2 ? 1 : 0);
		TestEqual(*FString::Printf(TEXT("grade %d burst: streaks"), G), W.Trooper->GetVaporLinesRunning(), G * 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFlightVapor, "EFP.Player.FlightVaporOnlyInAPerfectGlide", SteerFlags)
bool FEFPFlightVapor::RunTest(const FString&)
{
	// The user 2026-11-27: the air off the hands and feet, and the mist and blur at speed, only at Perfect (the glide).
	const FEFPTuning& T = FEFPTuning::Get();
	TestTrue(TEXT("a Perfect glide"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Gliding, EGaugeGrade::Perfect));
	TestTrue(TEXT("a Good glide"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Gliding, EGaugeGrade::Good));
	TestEqual(TEXT("Normal: none"), AEFPPlayer::VaporLineCount(EGaugeGrade::Normal), 0);
	TestEqual(TEXT("Good: the hands"), AEFPPlayer::VaporLineCount(EGaugeGrade::Good), 2);
	TestEqual(TEXT("Perfect: the hands and the feet"), AEFPPlayer::VaporLineCount(EGaugeGrade::Perfect), 4);
	TestFalse(TEXT("not a Normal glide"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Gliding, EGaugeGrade::Normal));
	TestTrue(TEXT("a Perfect kick too"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Kicking, EGaugeGrade::Perfect));
	TestTrue(TEXT("and the burst"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Burst, EGaugeGrade::Good));
	TestFalse(TEXT("not standing on the rail"), AEFPPlayer::WantsFlightVapor(EEFPPlayerState::Ready, EGaugeGrade::Perfect));
	TestEqual(TEXT("slow: no mist, no more blur"), AEFPPlayer::VaporLevelFor(T.VaporSpeedMin - 1.f), 0.f);
	TestEqual(TEXT("fast: all of it"), AEFPPlayer::VaporLevelFor(T.VaporSpeedFull + 1.f), 1.f);

	for (int32 G = 0; G < 3; G++)
	{
		FEFPSteerWorld W(0);
		W.Trooper->BeginReady();
		W.Trooper->DebugPressGauge(G == 0 ? 0.f : G == 1 ? 0.8f : 0.95f);
		if (!TestTrue(TEXT("gets into the glide"), W.StepUntil(6.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Gliding; }))) continue;
		W.Step(0.3f);
		if (W.Trooper->GetState() != EEFPPlayerState::Gliding) { AddInfo(TEXT("the glide ended early")); continue; }
		const bool bPerfect = G == 2;
		TestEqual(*FString::Printf(TEXT("grade %d: streaks running (none, the hands, the hands and feet)"), G), W.Trooper->GetVaporLinesRunning(), G * 2);
		if (!bPerfect)
		{
			TestEqual(TEXT("below Perfect: no blur level"), W.Trooper->GetVaporLevel(), 0.f);
			TestEqual(TEXT("below Perfect: no mist"), W.Trooper->GetLiveMistPuffs(), 0);
			continue;
		}
		// One at each hand and foot
		const USkeletalMeshComponent* Body = W.Trooper->GetModel();
		const FName Ends[4] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
		for (int32 i = 0; i < 4 && Body; i++)
			TestTrue(*FString::Printf(TEXT("wisps %d from its limb's end"), i), FVector::Dist(W.Trooper->GetVaporLineAt(i), Body->GetSocketLocation(Ends[i])) < 60.0);
		// (vapour wisps left along the way, not the old ribbon - the user, 11-27 later)
		TestTrue(TEXT("wisps in the air"), W.Trooper->GetLiveWisps() > 0);
		AddInfo(FString::Printf(TEXT("Perfect glide 0.3 s in: vapour level %.2f, %d puffs, %d wisps"), W.Trooper->GetVaporLevel(), W.Trooper->GetLiveMistPuffs(), W.Trooper->GetLiveWisps()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPZoneDim, "EFP.Flow.ZoneDimWhileBriefingAndScouting", SteerFlags)
bool FEFPZoneDim::RunTest(const FString&)
{
	FEFPTestWorld W;
	W.Stage->ClearStage();
	W.Stage->Destroy();
	AEFPGameMode* M = W.World->SpawnActor<AEFPGameMode>();
	W.Stage = M->GetStage();
	TestTrue(TEXT("the dimming material is in"), M->HasZoneDimMaterial());
	TestEqual(TEXT("observing"), (int32)M->GetFlowState(), (int32)EEFPFlowState::Observe);
	W.Step(0.6f);
	TestTrue(FString::Printf(TEXT("faded in while briefing (%.2f)"), M->GetZoneDim()), M->GetZoneDim() > 0.99f);
	W.StepUntil(4.5f, [&] { return M->GetFlowState() == EEFPFlowState::Scout; });
	W.Step(0.3f);
	TestTrue(TEXT("still in while scouting"), M->GetZoneDim() > 0.99f);
	M->ConfirmSortie();
	W.Step(0.6f);
	TestTrue(FString::Printf(TEXT("out once the sortie starts (%.2f)"), M->GetZoneDim()), M->GetZoneDim() < 0.01f);
	// A boss has no zone: nothing dims.
	int32 Boss = -1;
	for (int32 i = 0; i < EFPStages::Num(); i++)
		if (EFPStages::Get(i).bBoss) { Boss = i; break; }
	if (Boss >= 0)
	{
		M->LoadStage(Boss);
		W.Stage = M->GetStage();
		W.Step(0.8f);
		TestTrue(TEXT("a boss stays undimmed"), M->GetZoneDim() < 0.01f);
	}
	return true;
}

#endif
