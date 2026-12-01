// The trooper on the rail, in the air and kicking (spec: 검증 기준 · 플레이). Run: Automation RunTests EFP.Player

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Player/EFPLaunchRail.h"
#include "Train/EFPTrain.h"
#include "Player/EFPPlayer.h"
#include "Core/EFPWeaponStats.h"
#include "Player/EFPKatanaComponent.h"
#include "Player/EFPKickComponent.h"
#include "Player/EFPTrooperAnimInstance.h"
#include "NiagaraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Destruction/EFPTarget.h"
#include "Stage/EFPStageData.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPBoss.h"
#include "Core/EFPTuning.h"
#include "Core/EFPSound.h"
#include "NiagaraSystem.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTrauma.h"
#include "Stage/EFPStage.h"
#include "GameFramework/WorldSettings.h"
#include "Core/EFPAssets.h"
#include "Engine/SkeletalMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags PlayFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Stage + rail at the front bearing + trooper on it. */
	struct FEFPPlayWorld : FEFPTestWorld
	{
		AEFPLaunchRail* Rail = nullptr;
		AEFPPlayer* Trooper = nullptr;

		explicit FEFPPlayWorld(int32 StageIndex)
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPRailShape, "EFP.Player.LaunchDeckOnTheFlatcar", PlayFlags)
bool FEFPRailShape::RunTest(const FString&)
{
	const float Len = AEFPLaunchRail::FlatLengthM + AEFPLaunchRail::CurveLengthM;
	TestNearlyEqual(TEXT("flat run"), AEFPLaunchRail::ProfileM(AEFPLaunchRail::FlatLengthM), 0.f, 1e-4f);
	TestNearlyEqual(TEXT("lip rise"), AEFPLaunchRail::ProfileM(Len), AEFPLaunchRail::LipRiseM, 1e-3f);
	TestNearlyEqual(TEXT("take-off slope"), AEFPLaunchRail::SlopeAt(Len), FMath::Tan(FMath::DegreesToRadians(20.f)), 1e-3f);
	float Last = 0.f;
	for (float S = 0.f; S <= Len; S += 0.25f)
	{
		const float Sl = AEFPLaunchRail::SlopeAt(S);
		TestTrue(TEXT("the jump only steepens"), Sl >= Last - 1e-5f);
		Last = Sl;
	}

	FEFPPlayWorld W(0);
	const FVector Anchor = W.Stage->GetActorLocation();
	const FVector Start = W.Rail->GetPadStart(), End = W.Rail->GetPadEnd();
	// On the flatcar behind the tender of the train at the front bearing: on its deck, near its outer edge
	const FTransform Train = AEFPTrain::PoseAt(Anchor, 180.f);
	const FVector Local = Train.InverseTransformPosition(Start);
	const FBox Car = AEFPTrain::FlatcarLocal();
	AddInfo(FString::Printf(TEXT("flatcar x %.1f..%.1f y %.1f..%.1f top %.1f m in the train; deck start (%.1f, %.1f, %.1f) m; lip %.1f m from the structure, %.1f m up"),
		Car.Min.X / EFP::M, Car.Max.X / EFP::M, Car.Min.Y / EFP::M, Car.Max.Y / EFP::M, Car.Max.Z / EFP::M,
		Local.X / EFP::M, Local.Y / EFP::M, Local.Z / EFP::M, FVector::Dist2D(End, Anchor) / EFP::M, (End.Z - Anchor.Z) / EFP::M));
	TestTrue(TEXT("flatcar behind the tender"), Car.IsValid && Car.Max.X < -10.0 * EFP::M);
	// The deck lies across the car, its middle over the car's middle (2026-11-19): the start (its back end) is out
	// past the car's outer edge, level with the car's deck.
	const FVector Mid = Train.InverseTransformPosition(W.Rail->GetActorTransform().TransformPosition(FVector(AEFPLaunchRail::DeckMiddleM * EFP::M, 0, 0)));
	TestNearlyEqual(TEXT("deck middle over the car's middle (across)"), (float)(Mid.Y / EFP::M), (float)(Car.GetCenter().Y / EFP::M), 0.05f);
	TestNearlyEqual(TEXT("deck middle over the car's middle (along)"), (float)(Mid.X / EFP::M), (float)(Car.GetCenter().X / EFP::M), 0.05f);
	TestTrue(TEXT("the start out past the car's outer edge"), Local.Y > Car.Max.Y && Local.X > Car.Min.X && Local.X < Car.Max.X);
	TestTrue(TEXT("just above its deck"), Local.Z > Car.Max.Z && Local.Z < Car.Max.Z + 50.0);
	FVector In = Anchor - Start;
	In.Z = 0.0;
	TestTrue(TEXT("points at the island"), (W.Rail->GetForward() | In.GetSafeNormal()) > 0.9999);
	TestNearlyEqual(TEXT("lip still about 200 m out"), (float)(FVector::Dist2D(End, Anchor) / EFP::M), 200.f, 3.f);
	TestNearlyEqual(TEXT("lip at the spec's 79.8 m"), (float)((End.Z - Anchor.Z) / EFP::M), 79.82f, 1.f);
	const FEFPRampPath& Ramp = W.Trooper->GetRamp();
	AddInfo(FString::Printf(TEXT("ride line %.2f m, %d points"), Ramp.Length / EFP::M, Ramp.Points.Num()));
	TestNearlyEqual(TEXT("ride line about 22 m"), (float)(Ramp.Length / EFP::M), 22.1f, 0.5f);
	// The last point is smoothed with the one before it (as in Unity), so it sits a few cm under the lip.
	TestNearlyEqual(TEXT("ride line ends on the lip"), (float)(Ramp.End().Z / EFP::M), (float)(End.Z / EFP::M), 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickBody, "EFP.Player.KickBodyDrivesTheLegDownTheKick", PlayFlags)
bool FEFPKickBody::RunTest(const FString&)
{
	// The kick pose's straight leg (actor frame: forward, KickPoseDrop below) must end up along the kick, with the
	// chest to the sky, for any kick direction - straight down too.
	const double Drop = FMath::DegreesToRadians(FEFPTuning::Get().KickPoseDrop);
	const FVector Leg(FMath::Cos(Drop), 0.0, -FMath::Sin(Drop));
	const FVector Front(FMath::Sin(Drop), 0.0, FMath::Cos(Drop));
	for (const FVector& D : { FVector(1, 0, -0.5), FVector(0.3, -1, -2), FVector(1, 0, 0), FVector(0, 0, -1), FVector(-1, 1, 0.2) })
	{
		const FQuat Q = AEFPPlayer::KickFacing(D, FVector::ForwardVector);
		TestTrue(TEXT("leg along the kick"), Q.RotateVector(Leg).Equals(D.GetSafeNormal(), 1e-3));
		TestTrue(TEXT("chest not to the ground"), Q.RotateVector(Front).Z >= -1e-3);
	}

	// In play: the body is the user's character, it runs the kick clips and its sole leads the kick.
	FEFPPlayWorld W(0);
	USkeletalMeshComponent* Body = W.Trooper->GetModel();
	if (!TestNotNull(TEXT("trooper mesh"), Body ? Body->GetSkeletalMeshAsset() : nullptr)) return false;
	if (!TestNotNull(TEXT("code-driven anim instance"), W.Trooper->GetTrooperAnim())) return false;
	// (45° down from 40 m: it lands on the island 20 m short of the structure, where the shockwave goes off; a kick spent
	// on the structure has none)
	const FVector Center = W.Stage->GetActorLocation() + FVector(-60.0, 0.0, 40.0) * EFP::M;
	W.Trooper->DebugKickFrom(Center, FVector(1, 0, -1), EGaugeGrade::Normal, 1.f);
	W.Frame();
	const UEFPTrooperAnimInstance* Anim = W.Trooper->GetTrooperAnim();
	// (no streaks at Normal - the user 2026-11-27)
	TestEqual(TEXT("no streaks in a Normal kick"), W.Trooper->GetVaporLinesRunning(), 0);
	TestTrue(TEXT("kick start playing"), Anim->GetLayers().ContainsByPredicate([](const FEFPAnimLayer& L)
		{ return L.Anim && L.Anim->GetName() == TEXT("AS_Trooper_KickStart") && L.Target > 0.f; }));
	W.StepUntil(0.4f, [&] { return W.Trooper->GetState() != EEFPPlayerState::Kicking; });
	if (W.Trooper->GetState() == EEFPPlayerState::Kicking)
	{
		TestTrue(TEXT("kick held after the start"), Anim->GetLayers().ContainsByPredicate([](const FEFPAnimLayer& L)
			{ return L.Anim && L.Anim->GetName() == TEXT("AS_Trooper_KickHold") && L.Target > 0.f; }));
		const FVector D = W.Trooper->GetKick()->GetDirection();
		const FVector Foot = Body->GetSocketLocation(TEXT("foot_r"));
		const FVector Sphere = W.Trooper->GetKick()->GetCenter();
		AddInfo(FString::Printf(TEXT("sole %.0f cm ahead of the kick centre, %.0f cm off its line"),
			(Foot - Sphere) | D, ((Foot - Sphere) - D * ((Foot - Sphere) | D)).Size()));
		TestTrue(TEXT("the foot leads the kick"), ((Foot - Sphere) | D) > 20.0);
	}
	TestFalse(TEXT("no blast before the shockwave"), W.Trooper->GetKick()->HasBlasted());
	W.StepUntil(3.5f, [&] { return W.Trooper->GetState() != EEFPPlayerState::Kicking; });
	W.Frame();
	TestTrue(TEXT("the impact frame goes off with the shockwave"), W.Trooper->GetKick()->HasBlasted());
	TestNotNull(TEXT("the impact frame loads"), LoadObject<UNiagaraSystem>(nullptr, *FEFPTuning::Get().KickBlastSystem));
	// The vapour streaks stay short of the camera: 6 m behind in the glide, 3 m in the attack
	const FEFPTuning& T = FEFPTuning::Get();
	TestTrue(TEXT("glide streak short of the camera"), T.VaporLineLifetime * T.LaunchSpeeds[2] < 6.f);
	TestTrue(TEXT("attack streak short of the camera"), T.VaporLineAttackLifetime * T.KickSpeed < 3.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickNoRange, "EFP.Player.KickGoesUntilItMeetsSomething", PlayFlags)
bool FEFPKickNoRange::RunTest(const FString&)
{
	// 2026-11-25, the user ("허공에 박치기"): a kick clicked early in the glide, ~190 m out, used to stop after 3 s / 180 m
	// - 6 m short of 1-2's tower, 4.5 m up - and go off there (impact frame, hitstop, boom) in the empty air.
	{
		FEFPPlayWorld W(1);
		const FVector Aim = W.Stage->SpecToWorld(FVector(-3.5f, 3.2f, 0.f)); // the west tower's first floor (11-26: two towers)
		const FVector From = W.Stage->GetActorLocation() + FVector(-190.0, -2.2, 60.0) * EFP::M;
		W.Trooper->DebugKickFrom(From, Aim - From, EGaugeGrade::Perfect, 1.f);
		W.StepUntil(6.f, [&] { return W.Trooper->GetState() != EEFPPlayerState::Kicking; });
		UEFPKickComponent* K = W.Trooper->GetKick();
		TestFalse(TEXT("met the tower, not the empty air"), K->HasWhiffed());
		TestTrue(TEXT("made contact"), K->GetContactStamp() >= 0.0);
		// (Perfect: it breaks the wooden floor and goes on through, into the sand behind the tower)
		TestTrue(TEXT("broke the floor it was aimed at"), K->GetBodiesDestroyed() > 0);
		AddInfo(FString::Printf(TEXT("ended %.1f m off the tower's middle"), FVector::Dist2D(K->GetCenter(), W.Stage->GetActorLocation()) / EFP::M));
	}
	// Into the open sky: on until it leaves the play area, then it ends quietly - nothing hit, nothing goes off.
	{
		FEFPPlayWorld W(1);
		W.Trooper->DebugKickFrom(W.Stage->GetActorLocation() + FVector(-60.0, 40.0, 40.0) * EFP::M, FVector(-1, 0, 0.3), EGaugeGrade::Perfect, 1.f);
		W.StepUntil(10.f, [&] { return W.Trooper->GetState() != EEFPPlayerState::Kicking; });
		TestEqual(TEXT("ended out of the play area"), (int32)W.Trooper->GetLastEnd(), (int32)EEFPAttemptEnd::OutOfBounds);
		TestTrue(TEXT("met nothing"), W.Trooper->GetKick()->HasWhiffed());
		TestFalse(TEXT("no shockwave or impact frame"), W.Trooper->GetKick()->HasBlasted());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPPerfectStart, "EFP.Player.PerfectGaugeRunsTheRailAndGlides", PlayFlags)
bool FEFPPerfectStart::RunTest(const FString&)
{
	FEFPPlayWorld W(0);
	int32 Launches = 0;
	W.Trooper->OnLaunched.AddLambda([&] { Launches++; });
	W.Trooper->BeginReady();
	// The first Space: down into the crouch, the gauge starts swinging.
	W.Trooper->PressGauge();
	if (!TestTrue(TEXT("gauge active"), W.Trooper->IsGaugeActive())) return false;
	W.Trooper->DebugPressGauge(0.95f);
	TestEqual(TEXT("grade"), (int32)W.Trooper->GetGrade(), (int32)EGaugeGrade::Perfect);
	W.Frame();
	TestEqual(TEXT("bursting"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Burst);
	const float Pop = W.Trooper->GetRideSpeedMS();
	TestTrue(FString::Printf(TEXT("popped off at about half the launch speed (%.1f m/s)"), Pop), Pop > 0.5f * 38.f && Pop < 0.7f * 38.f);
	// It builds up all the way to the lip, and the feet are heard on the deck
	float Last = Pop;
	bool bBuilds = true;
	while (W.Trooper->GetState() == EEFPPlayerState::Burst)
	{
		W.Frame();
		if (W.Trooper->GetState() != EEFPPlayerState::Burst) break;
		bBuilds &= W.Trooper->GetRideSpeedMS() >= Last - 1e-3f;
		Last = W.Trooper->GetRideSpeedMS();
	}
	TestTrue(TEXT("faster with every step"), bBuilds);
	TestTrue(FString::Printf(TEXT("near the launch speed at the lip (%.1f m/s)"), Last), Last > 0.9f * 38.f);
	AddInfo(FString::Printf(TEXT("footsteps in the run: %d"), W.Trooper->GetStepsTaken()));
	TestTrue(TEXT("footsteps heard"), W.Trooper->GetStepsTaken() >= 2);
	if (!TestTrue(TEXT("leaves the lip"), W.StepUntil(4.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Gliding; }))) return false;
	TestEqual(TEXT("launched once"), Launches, 1);
	const float V = FEFPTuning::Get().LaunchSpeeds[2];
	TestNearlyEqual(TEXT("launch forward"), W.Trooper->GetForwardSpeedMS(), V * FMath::Cos(FMath::DegreesToRadians(20.f)), 0.3f);
	TestTrue(TEXT("launched at the lip"), W.Trooper->GetFeet().Equals(W.Rail->GetPadEnd(), 60.0));
	// Gliding hands-off for a moment: it keeps going toward the island.
	const double X0 = W.Trooper->GetFeet().X;
	W.Step(1.f);
	TestTrue(TEXT("glides toward the island"), W.Trooper->GetFeet().X > X0 + 30.0 * EFP::M);
	TestEqual(TEXT("still gliding"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Gliding);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSpaceStartsTheSwing, "EFP.Player.SpaceStartsTheGaugeAndItSwings", PlayFlags)
bool FEFPSpaceStartsTheSwing::RunTest(const FString&)
{
	FEFPPlayWorld W(0);
	W.Trooper->BeginReady();
	// No press: it waits on the rail as long as it takes.
	W.Step(4.f);
	TestEqual(TEXT("still ready"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Ready);
	TestFalse(TEXT("no gauge yet"), W.Trooper->IsGaugeActive());
	// The first Space starts the gauge; it rises over one sweep, then comes back down.
	W.Trooper->PressGauge();
	TestTrue(TEXT("gauge active"), W.Trooper->IsGaugeActive());
	const float Sweep = FEFPTuning::Get().GaugeSweepDuration;
	W.Step(Sweep * 0.5f);
	const float Rising = W.Trooper->GetGaugeValue();
	TestTrue(FString::Printf(TEXT("rising (%.2f)"), Rising), Rising > 0.3f && Rising < 0.7f);
	W.Step(Sweep * 0.45f);
	const float Top = W.Trooper->GetGaugeValue();
	TestTrue(FString::Printf(TEXT("near the top (%.2f)"), Top), Top > 0.85f);
	W.Step(Sweep * 0.5f);
	TestTrue(TEXT("swings back down"), W.Trooper->GetGaugeValue() < Top - 0.3f);
	W.Step(Sweep * 2.f);
	TestEqual(TEXT("keeps swinging, no auto start"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Ready);
	// The second Space judges where it is and bursts.
	W.Trooper->PressGauge();
	W.Frame();
	TestEqual(TEXT("bursting"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Burst);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPHandsOffGlide, "EFP.Player.HandsOffGlideCrossesTheStructureHigh", PlayFlags)
bool FEFPHandsOffGlide::RunTest(const FString&)
{
	// Spec (measured in Unity): hands off, about 68 m up 50 m before the structure and about 45 m over it.
	FEFPPlayWorld W(0);
	W.Trooper->BeginReady();
	// Off with a plain (Normal) start, then the ride: about 3.5 s to the lip.
	W.Trooper->DebugPressGauge(0.f);
	if (!TestTrue(TEXT("airborne"), W.StepUntil(6.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Gliding; }))) return false;
	W.StepUntil(12.f, [&] { return W.Trooper->GetFeet().X > -50.0 * EFP::M || W.Trooper->GetState() != EEFPPlayerState::Gliding; });
	const float At50 = W.Trooper->GetAltitudeM();
	W.StepUntil(4.f, [&] { return W.Trooper->GetFeet().X > 0.0 || W.Trooper->GetState() != EEFPPlayerState::Gliding; });
	const float Over = W.Trooper->GetAltitudeM();
	AddInfo(FString::Printf(TEXT("Normal start, hands off: %.1f m at 50 m out, %.1f m over the structure"), At50, Over));
	TestEqual(TEXT("still gliding over the structure"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Gliding);
	TestTrue(TEXT("≈ 68 m at 50 m out"), FMath::Abs(At50 - 68.f) < 6.f);
	TestTrue(TEXT("≈ 45 m over the structure"), FMath::Abs(Over - 45.f) < 6.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAttackSpin, "EFP.Player.AttackSpinsOnceWithASonicBoom", PlayFlags)
bool FEFPAttackSpin::RunTest(const FString&)
{
	const float T = FEFPTuning::Get().AttackSpinTime;
	TestEqual(TEXT("starts square"), AEFPPlayer::AttackSpin(0.f, T), 0.f);
	const float Mid = AEFPPlayer::AttackSpin(T * 0.5f, T);
	TestTrue(FString::Printf(TEXT("more than half round at half time (%.2f rad)"), Mid), Mid > PI && Mid < 2.f * PI);
	TestTrue(TEXT("never back"), AEFPPlayer::AttackSpin(T * 0.9f, T) > Mid);
	TestEqual(TEXT("done after one turn"), AEFPPlayer::AttackSpin(T, T), 0.f);

	FEFPPlayWorld W(0);
	const FVector Center = W.Stage->GetActorLocation() + FVector(-60.0, 0.0, 40.0) * EFP::M;
	TestFalse(TEXT("no boom yet"), W.Trooper->HasSonicBoomed());
	W.Trooper->DebugKickFrom(Center, FVector(1, 0, -0.6), EGaugeGrade::Normal, 1.f);
	TestTrue(TEXT("the kick booms"), W.Trooper->HasSonicBoomed());
	W.Frame();
	TestTrue(TEXT("spinning into the kick"), W.Trooper->GetAttackSpin() > 0.f);
	W.Step(T + 0.05f);
	TestEqual(TEXT("squared up on the line"), W.Trooper->GetAttackSpin(), 0.f);

	FEFPPlayWorld K(0);
	K.Trooper->DebugChargeFrom(Center, FVector(1, 0, -0.6), EGaugeGrade::Normal);
	TestTrue(TEXT("the katana's charge booms too"), K.Trooper->HasSonicBoomed());
	K.Frame();
	TestTrue(TEXT("and spins"), K.Trooper->GetAttackSpin() > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSpeedShock, "EFP.Player.SpeedShockwavesPastTheSpeedLine", PlayFlags)
bool FEFPSpeedShock::RunTest(const FString&)
{
	// The attack (kick 60 m/s) is past the line: the air breaks once, then a ring every SpeedShockSpacing m.
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPPlayWorld W(0);
	const FVector Center = W.Stage->GetActorLocation() + FVector(-60.0, 0.0, 40.0) * EFP::M;
	TestEqual(TEXT("none on the train"), W.Trooper->GetSpeedShockRings(), 0);
	const int32 Breaks0 = EFPSound::PlayCount(EEFPSfx::SpeedBreak), Rings0 = EFPSound::PlayCount(EEFPSfx::SpeedRing);
	W.Trooper->DebugKickFrom(Center, FVector(1, 0, -0.3), EGaugeGrade::Normal, 1.f);
	W.Step(0.1f);
	TestTrue(TEXT("past the line in the kick"), W.Trooper->IsOverShockSpeed());
	TestEqual(TEXT("the air breaks once"), W.Trooper->GetSpeedShockRings(), 1);
	const float Run = 0.5f;
	W.StepUntil(Run, [&] { return W.Trooper->GetState() != EEFPPlayerState::Kicking; });
	const int32 Rings = W.Trooper->GetSpeedShockRings();
	AddInfo(FString::Printf(TEXT("kick: %d rings in %.1f s"), Rings, Run + 0.1f));
	TestTrue(TEXT("rings left behind along the way"), Rings >= 1 + FMath::FloorToInt(T.KickSpeed * Run / T.SpeedShockSpacing) - 1);
	TestEqual(TEXT("the kick's own boom is the break's sound"), EFPSound::PlayCount(EEFPSfx::SpeedBreak), Breaks0);
	TestEqual(TEXT("each ring after it sounds"), EFPSound::PlayCount(EEFPSfx::SpeedRing) - Rings0, Rings - 1);

	// A Perfect kick's own sonic boom is the break: no second ring on top of it.
	FEFPPlayWorld P(0);
	P.Trooper->DebugKickFrom(Center, FVector(1, 0, -0.3), EGaugeGrade::Perfect, 1.f);
	P.Step(0.1f);
	TestTrue(TEXT("Perfect: past the line"), P.Trooper->IsOverShockSpeed());
	TestEqual(TEXT("Perfect: the boom stands for the break"), P.Trooper->GetSpeedShockRings(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAfterKickLands, "EFP.Player.AfterTheKickItFallsAndLands", PlayFlags)
bool FEFPAfterKickLands::RunTest(const FString&)
{
	// A kick ended in the open air: the trooper drops onto what is below and lands, not hanging where it ended. (Since
	// 2026-11-25 a kick has no range: sideways, away from everything, it goes on until it leaves the play area.)
	FEFPPlayWorld W(0);
	const FVector Center = W.Stage->GetActorLocation() + FVector(-120.0, 0.0, 30.0) * EFP::M;
	W.Trooper->DebugKickFrom(Center, FVector(0, 1, 0), EGaugeGrade::Normal, 1.f); // sideways, away from everything
	if (!TestTrue(TEXT("kick ends"), W.StepUntil(8.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Done; }))) return false;
	const double ZEnd = W.Trooper->GetFeet().Z;
	TestFalse(TEXT("not landed in the air"), W.Trooper->HasLanded());
	TestTrue(TEXT("lands"), W.StepUntil(6.f, [&] { return W.Trooper->HasLanded(); }));
	AddInfo(FString::Printf(TEXT("dropped %.1f m"), (ZEnd - W.Trooper->GetFeet().Z) / EFP::M));
	TestTrue(TEXT("came down"), ZEnd - W.Trooper->GetFeet().Z > 10.0 * EFP::M);
	const FVector Landed = W.Trooper->GetFeet();
	W.Step(0.5f);
	TestTrue(TEXT("stays down"), W.Trooper->GetFeet().Equals(Landed, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSoundsLoad, "EFP.Player.SoundsAreThere", PlayFlags)
bool FEFPSoundsLoad::RunTest(const FString&)
{
	TestEqual(TEXT("7 metal-deck footsteps"), EFPSound::NumTakes(EEFPSfx::Step), 7);
	TestEqual(TEXT("17 jumps"), EFPSound::NumTakes(EEFPSfx::Jump), 17);
	TestEqual(TEXT("20 landings"), EFPSound::NumTakes(EEFPSfx::Land), 20);
	for (EEFPSfx S : { EEFPSfx::Pop, EEFPSfx::Rush, EEFPSfx::SonicBoom, EEFPSfx::Slash, EEFPSfx::SpeedBreak })
		TestEqual(FString::Printf(TEXT("sfx %d"), (int32)S), EFPSound::NumTakes(S), 1);
	TestEqual(TEXT("three speed-ring takes"), EFPSound::NumTakes(EEFPSfx::SpeedRing), 3);
	for (EEFPSfx S : { EEFPSfx::KickHit, EEFPSfx::KickBoom, EEFPSfx::Whoosh })
		TestEqual(FString::Printf(TEXT("sfx %d: two takes"), (int32)S), EFPSound::NumTakes(S), 2);
	TestNotNull(TEXT("flight wind loop"), EFPSound::FlightWind());
	// The wind comes up in flight
	FEFPPlayWorld W(0);
	TestEqual(TEXT("on the rail: no wind"), W.Trooper->GetWindLevel(), 0.f);
	W.Trooper->DebugChargeFrom(W.Stage->GetActorLocation() + FVector(-80.0, 0.0, 60.0) * EFP::M, FVector(1, 0, -0.2), EGaugeGrade::Normal);
	W.Step(1.f);
	TestTrue(FString::Printf(TEXT("wind up in the glide (%.2f)"), W.Trooper->GetWindLevel()), W.Trooper->GetWindLevel() > 0.15f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickTwoPosts, "EFP.Player.KickThroughTwoWoodPostsSpendsExactly80", PlayFlags)
bool FEFPKickTwoPosts::RunTest(const FString&)
{
	// 1-1: a level kick down the left posts (x -1.5, z -1.5 then +1.5), Normal power, altitude ×1.
	FEFPPlayWorld W(0);
	W.Step(0.6f);
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, EGaugeGrade::Normal, 1.f);
	TestNearlyEqual(TEXT("start power"), W.Trooper->GetLastKickPower(), 100.f, 1e-3f);
	// 60 m/s: 8 m takes 0.14 s of game time; the hitstop pauses 0.08 s on top of that. With hitstop as a tiny
	// time step instead of a pause, the second post broke from a bogus contact impulse before the kick got there.
	W.Step(0.4f);
	UEFPKickComponent* K = W.Trooper->GetKick();
	TestEqual(TEXT("posts broken"), K->GetBodiesDestroyed(), 2);
	TestNearlyEqual(TEXT("power spent"), K->GetInitialPower() - K->GetPower(), 80.f, 1e-3f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickStone240, "EFP.Player.AKickBreaksStoneOnlyPast240", PlayFlags)
bool FEFPKickStone240::RunTest(const FString&)
{
	// 1-3's stone bridge, kicked level into its side (the user, 11-27: a strong enough kick breaks stone, +0 never):
	// the strongest +0 kick (Perfect, the highest altitude: 225) stops on it; a +2 one (247.5) goes through.
	for (const int32 Level : { 0, 2 })
	{
		FEFPPlayWorld W(2);
		W.Trooper->SetWeaponStats(FEFPWeaponStats::Make(Level, 0));
		W.Step(0.6f);
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(0.f, 4.3f, -3.6f)), FVector::ForwardVector, EGaugeGrade::Perfect,
			FEFPTuning::Get().AltitudeMaxMultiplier);
		AEFPDamageableBody* Bridge = nullptr;
		for (AEFPDamageableBody* B : W.Stage->GetBodies())
			if (IsValid(B) && B->GetActorNameOrLabel() == TEXT("Bridge_Stone")) Bridge = B;
		bool bKickBroke = false; // (the kick itself, not what its shove slams the bridge into)
		const UEFPKickComponent* K = W.Trooper->GetKick();
		W.StepUntil(0.3f, [&] { if (Bridge && Bridge->IsBroken() && K->GetBodiesDestroyed() > 0) bKickBroke = true; return bKickBroke; });
		W.Step(1.5f);
		AddInfo(FString::Printf(TEXT("+%d: kick broke %d, shoved %d; the bridge %s afterwards"), Level, K->GetBodiesDestroyed(), K->GetBodiesShoved(),
			Bridge && Bridge->IsBroken() ? TEXT("broken (its shove's collisions)") : TEXT("whole")));
		if (Level == 0) TestEqual(TEXT("+0's strongest kick stops on the stone"), K->GetBodiesDestroyed(), 0);
		else TestTrue(TEXT("+2 Perfect from high goes through it"), K->GetBodiesDestroyed() > 0);
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickShovesArmour, "EFP.Player.KickShovesArmouredOffTheBridge", PlayFlags)
bool FEFPKickShovesArmour::RunTest(const FString&)
{
	// 1-3: the armoured one on the watchtower roof (feet (0, 9.8, 0), v5) can't be broken by a kick, only pushed: off
	// the roof, it dies of the fall.
	FEFPPlayWorld W(2);
	W.Step(0.6f);
	AEFPTarget* Guard = nullptr;
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPTarget* T = Cast<AEFPTarget>(B); T && T->GetKind() == ETargetKind::Armored) Guard = T;
	if (!TestNotNull(TEXT("guard"), Guard)) return false;
	TWeakObjectPtr<AEFPTarget> Weak(Guard);
	const FVector At = Guard->GetActorLocation();
	W.Trooper->DebugKickFrom(At - FVector(6.0 * EFP::M, 0, 0), FVector::ForwardVector, EGaugeGrade::Normal, 1.f);
	W.Step(0.2f);
	TestTrue(TEXT("the kick stopped at the guard"), !W.Trooper->GetKick()->IsActive());
	TestEqual(TEXT("shoved"), W.Trooper->GetKick()->GetBodiesShoved(), 1);
	TestTrue(TEXT("the kick itself didn't kill it"), Weak.IsValid() && !Weak->IsBroken());
	W.Step(2.5f);
	const bool bOff = !Weak.IsValid() || Weak->IsBroken() || Weak->GetActorLocation().Z < 4.0 * EFP::M;
	TestTrue(TEXT("off the bridge (fell, or died of the fall)"), bOff);
	return true;
}

namespace
{
	/** The guards of the stilt towers in front of and behind a main building (11-26): the main key's move leaves them. */
	bool OnASideTower(const AEFPTarget* T)
	{
		const FString N = T->GetActorNameOrLabel();
		return N == TEXT("Target_Back") || N == TEXT("Target_Front");
	}

	/** Targets of a kind still standing (any kind when Kind is unset), the side towers' guards aside. */
	int32 Standing(const AEFPStage* Stage, TOptional<ETargetKind> Kind = {})
	{
		int32 N = 0;
		for (const AEFPDamageableBody* B : Stage->GetBodies())
			if (const AEFPTarget* T = Cast<AEFPTarget>(B); T && !T->IsBroken() && (!Kind || T->GetKind() == *Kind) && !OnASideTower(T)) N++;
		return N;
	}
}

// ----- v5 layouts (docs/스테이지배치.md, 2026-11-21): the stacked stages, each cleared in one Normal kick -----
// Every line is the doc's engineering handoff (엔지니어링 인계): the middle line of the biggest bundle of sampled lines
// that clear the stage through its intended key, from 0° and from 90°. The trooper comes down Pitch below level
// toward the aim point along the bearing's inward line; the kick starts outside everything (backed out along the line).

namespace
{
	/** A spec (Unity) direction as the stage's world direction. */
	FVector SpecDir(const AEFPStage* Stage, const FVector& Spec)
	{
		return Stage->GetActorQuat().RotateVector(EFP::ToUE(Spec)).GetSafeNormal();
	}

	/** One handoff line: where the trooper comes in from (doc bearing), how steeply, through which point (spec m). */
	struct FLine { float Bearing; float Pitch; FVector Aim; };

	/** The kick down a line: Normal unless told, from the neutral 40 m unless told (Alt). Returns its spec direction. */
	FVector KickDown(FEFPPlayWorld& W, const FLine& L, EGaugeGrade G = EGaugeGrade::Normal, float Alt = 1.f)
	{
		const float B = FMath::DegreesToRadians(L.Bearing), P = FMath::DegreesToRadians(L.Pitch);
		const FVector Out(FMath::Sin(B), 0.f, -FMath::Cos(B));
		const FVector Dir = -Out * FMath::Cos(P) + FVector(0, -FMath::Sin(P), 0);
		FVector Start = L.Aim - Dir * 10.f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPSolveStart), false, W.Trooper);
		const FCollisionShape Ball = FCollisionShape::MakeSphere(FEFPTuning::Get().KickRadius * EFP::M + 10.0);
		for (int32 Back = 0; Back < 60 && W.World->OverlapAnyTestByObjectType(W.Stage->SpecToWorld(Start), FQuat::Identity,
			EFPCollision::Solid(), Ball, Q); Back++)
			Start -= Dir;
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(Start), SpecDir(W.Stage, Dir), G, Alt);
		return Dir;
	}

	FString LineName(const FLine& L)
	{
		return FString::Printf(TEXT("%.0f° pitch %.0f° at (%.2f, %.2f, %.2f)"), L.Bearing, L.Pitch, L.Aim.X, L.Aim.Y, L.Aim.Z);
	}

	/** Each line from a fresh stage, one kick (Normal from 40 m unless told): everyone dies. */
	void SolveLines(FAutomationTestBase& Test, int32 StageIndex, std::initializer_list<FLine> Lines, float Settle = 8.f,
		TFunction<void(FEFPPlayWorld&, const FString&)> Also = nullptr, EGaugeGrade G = EGaugeGrade::Normal, float Alt = 1.f)
	{
		for (const FLine& L : Lines)
		{
			FEFPPlayWorld W(StageIndex);
			W.Step(0.6f);
			KickDown(W, L, G, Alt);
			W.Step(Settle);
			TArray<FString> Left;
			for (const AEFPDamageableBody* B : W.Stage->GetBodies())
				if (const AEFPTarget* T = Cast<AEFPTarget>(B); T && !T->IsBroken() && !OnASideTower(T)) Left.Add(T->GetActorNameOrLabel());
			const FString What = EFPStages::Get(StageIndex).Code + TEXT(" ") + LineName(L);
			Test.AddInfo(FString::Printf(TEXT("%s: broke %d, left %s"), *What, W.Trooper->GetKick()->GetBodiesDestroyed(),
				Left.Num() ? *FString::Join(Left, TEXT(",")) : TEXT("none")));
			Test.TestEqual(*(What + TEXT(": everyone down in one kick")), Left.Num(), 0);
			if (Also) Also(W, What);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_1, "EFP.Player.Solve1_1BottomPostsDropAllThreeStoreys", PlayFlags)
bool FEFPSolve1_1::RunTest(const FString&)
{
	// Two ground posts in a line (80) from 0° and 90°, and the stone slab's side (90): the three storeys come down.
	SolveLines(*this, 0, { { 0.f, 12.f, FVector(-1.5f, 1.65f, 0) }, { 90.f, 12.f, FVector(0, 1.65f, -1.5f) }, { 0.f, 0.f, FVector(0, 4.25f, 0) } });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_1Catch, "EFP.Player.Solve1_1GroundLevelKickStillDropsTheSlab", PlayFlags)
bool FEFPSolve1_1Catch::RunTest(const FString&)
{
	// From the ground (×0.7) a Normal kick's 70 breaks only one of the two posts (80) and stops in the second with no end
	// shockwave (none off a block since 2026-11-19). What it can't break it shoves (the spec's min(power left × 25,
	// mass × 8) N·s: 750 on the 160 kg post, 4.7 m/s), and the post knocked out from under the slab breaks too: the
	// storeys come down all the same. Good (88) goes through both. 1-1 stays a practice stage with no catch (the user,
	// 2026-11-19).
	for (const EGaugeGrade G : { EGaugeGrade::Normal, EGaugeGrade::Good })
	{
		FEFPPlayWorld W(0);
		W.Step(0.6f);
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, G, 0.7f);
		W.Step(0.4f);
		const bool bGood = G == EGaugeGrade::Good;
		const TCHAR* What = bGood ? TEXT("Good") : TEXT("Normal");
		TestEqual(*FString::Printf(TEXT("%s: posts the kick broke"), What), W.Trooper->GetKick()->GetBodiesDestroyed(), bGood ? 2 : 1);
		TestEqual(*FString::Printf(TEXT("%s: posts it shoved"), What), W.Trooper->GetKick()->GetBodiesShoved(), bGood ? 0 : 1);
		TestFalse(*FString::Printf(TEXT("%s: no shockwave off a block"), What), W.Trooper->GetKick()->HasBlasted());
		W.Step(7.f);
		TestEqual(*FString::Printf(TEXT("%s: the storeys came down on everyone"), What), Standing(W.Stage), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_2, "EFP.Player.Solve1_2BothTowersInOneLineAlongTheRow", PlayFlags)
bool FEFPSolve1_2::RunTest(const FString&)
{
	// 2026-11-26: two stilt towers in a row along x (centres x ±3.5). Flat along the row from either end (90° / 270°),
	// a Normal kick goes through both first floors (40 + 40) and all six come down: the one-move answer.
	SolveLines(*this, 1, { { 90.f, 0.f, FVector(0, 3.2f, 0) }, { 270.f, 0.f, FVector(0, 3.2f, 0) },
		{ 90.f, 6.f, FVector(0, 3.2f, 0) }, { 270.f, 6.f, FVector(0, 3.2f, 0) } });
	// How steep the line can come: recorded, not held (the doc's table).
	for (const float Pitch : { 3.f, 8.f, 10.f, 12.f, 15.f, 20.f })
	{
		FEFPPlayWorld W(1);
		W.Step(0.6f);
		KickDown(W, { 90.f, Pitch, FVector(0, 3.2f, 0) });
		W.Step(8.f);
		AddInfo(FString::Printf(TEXT("1-2 along the row from 90° pitch %.0f° through (0, 3.2, 0): broke %d, %d left"), Pitch,
			W.Trooper->GetKick()->GetBodiesDestroyed(), Standing(W.Stage)));
	}
	// From the side (0°) a kick takes one tower's first floor (pitch 20°, the old single tower's line): the other tower's
	// targets stand (west three, east two).
	for (const float X : { -3.5f, 3.5f })
	{
		FEFPPlayWorld W(1);
		W.Step(0.6f);
		KickDown(W, { 0.f, 20.f, FVector(X, 2.5f, 0) });
		W.Step(8.f);
		TestEqual(*FString::Printf(TEXT("1-2 from 0° into the tower at x %.1f: only the other tower's stand"), X), Standing(W.Stage), X < 0.f ? 2 : 3);
	}
	// Down through the west top: glass deck (15), the top one (10), floor 2 (40), floor 1 (40) = 105 - from the height a
	// hands-off glide crosses at (45 m, ×1.06): its three.
	{
		FEFPPlayWorld W(1);
		W.Step(0.6f);
		KickDown(W, { 0.f, 75.f, FVector(-3.5f, 8.55f, 0.3f) }, EGaugeGrade::Normal, 1.06f);
		W.Step(8.f);
		// (2026-11-26, the towers post and beam: the girders the west tower sheds as it falls can take the east one with
		// it - then nobody is left. Its own three at least; how many stand is recorded.)
		AddInfo(FString::Printf(TEXT("1-2 down through the west tower's top: broke %d, %d left"), W.Trooper->GetKick()->GetBodiesDestroyed(), Standing(W.Stage)));
		TestTrue(TEXT("1-2 down through the west tower's top: its three down"), Standing(W.Stage) <= 2);
	}
	// Two stilts in a line along the row (80) take that tower; the next tower's stilts would be 80 more: recorded.
	{
		FEFPPlayWorld W(1);
		W.Step(0.6f);
		KickDown(W, { 90.f, 0.f, FVector(3.5f, 1.5f, 1.5f) });
		W.Step(8.f);
		AddInfo(FString::Printf(TEXT("1-2 the east stilts' row from 90°: broke %d, %d left"), W.Trooper->GetKick()->GetBodiesDestroyed(), Standing(W.Stage)));
		TestTrue(TEXT("1-2 the east stilts' row: at least the east tower's two down"), Standing(W.Stage) <= 3);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_3, "EFP.Player.Solve1_3PiersDropTheBridgeAndTheTower", PlayFlags)
bool FEFPSolve1_3::RunTest(const FString&)
{
	// The same end's two piers from 0°, the same row's from 90°, and the bridge's side (90): the bridge, the tower and
	// both huts come down, the armoured one from 9.8 m.
	// (since 11-27 the stone bridge is past a +0 kick: the wooden stringers under it, level from the side, 75°, instead)
	SolveLines(*this, 2, { { 0.f, 12.f, FVector(-4.55f, 1.9f, 0) }, { 90.f, 8.f, FVector(0, 1.9f, 1.2f) }, { 75.f, 0.f, FVector(0, 3.8f, 0) } });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_4Gate, "EFP.Player.Solve1_4GatePostsDropTheLintelOnTheBig", PlayFlags)
bool FEFPSolve1_4Gate::RunTest(const FString&)
{
	// Two gate posts in a line beside the big one (0°) and over its head (90°): lintel and watchtower come down on it,
	// the three above fall, and the kick never touches the big one.
	SolveLines(*this, 3, { { 0.f, 16.f, FVector(-2, 2.9f, 0) }, { 90.f, 12.f, FVector(0, 3.4f, -1.75f) } }, 8.f,
		[this](FEFPPlayWorld& W, const FString& What)
		{
			TestEqual(*(What + TEXT(": two gate posts")), W.Trooper->GetKick()->GetBodiesDestroyed(), 2);
			for (const AEFPDamageableBody* B : W.Stage->GetBodies())
				if (const AEFPTarget* T = Cast<AEFPTarget>(B); IsValid(T) && T->GetKind() == ETargetKind::Big)
					TestEqual(*(What + TEXT(": the kick never touched the big one")), T->GetDirectHits(), 0);
		});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve2_1Kick, "EFP.Player.Solve2_1KickedStoneRoofDropsBothStoreys", PlayFlags)
bool FEFPSolve2_1Kick::RunTest(const FString&)
{
	// The katana's lesson has a kick way round it (the doc's open point): the ground floor's stone roof, side on (90).
	SolveLines(*this, 5, { { 0.f, 30.f, FVector(-0.05f, 3.15f, 0) }, { 90.f, 30.f, FVector(0, 2.9f, -0.05f) } });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve2_2Chain, "EFP.Player.Solve2_2AnyTankSetsOffAllFour", PlayFlags)
bool FEFPSolve2_2Chain::RunTest(const FString&)
{
	// The top tank from 0° and 90°: four go off, the rack's three storeys and the pump house break, everyone dies.
	SolveLines(*this, 6, { { 0.f, 30.f, FVector(0.8f, 11.15f, 0) }, { 90.f, 22.f, FVector(1.85f, 11.65f, -0.05f) } });
	// The bottom one lit straight (it can't be seen past the rack, but any tank does it): each goes off where it stood.
	FEFPPlayWorld W(6);
	W.Step(0.6f);
	TMap<FString, FVector> Start;
	for (AEFPDamageableBody* B : W.Stage->GetBodies())
		if (AEFPExplosive* E = Cast<AEFPExplosive>(B)) Start.Add(E->GetActorNameOrLabel(), E->GetActorLocation());
	int32 Booms = 0;
	W.Stage->OnExplosion.AddLambda([&](AEFPExplosive* E)
	{
		Booms++;
		const FVector* From = Start.Find(E->GetActorNameOrLabel());
		const double Moved = From ? (E->GetActorLocation() - *From).Size() / EFP::M : -1.0;
		TestTrue(FString::Printf(TEXT("%s went off where it stood (%.2f m off)"), *E->GetActorNameOrLabel(), Moved), Moved >= 0.0 && Moved < 0.3);
	});
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPExplosive* E = Cast<AEFPExplosive>(B); E && E->GetActorNameOrLabel() == TEXT("Tank_1")) E->ReceiveKick(100.f, FVector::ForwardVector);
	W.Step(6.f);
	TestEqual(TEXT("the bottom tank: all four went off"), Booms, 4);
	TestEqual(TEXT("the bottom tank: nobody left"), Standing(W.Stage), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve2_3Crane, "EFP.Player.Solve2_3TwoLegsDropTheCabOnTheBig", PlayFlags)
bool FEFPSolve2_3Crane::RunTest(const FString&)
{
	// Two legs in a line over the big one's head from 0° and 90°: the crane comes down, the cab on the big one.
	SolveLines(*this, 7, { { 0.f, 16.f, FVector(-1.45f, 4.15f, 0) }, { 90.f, 16.f, FVector(0, 4.15f, -1.45f) } }, 9.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve2_4Floor, "EFP.Player.Solve2_4FirstFloorDropsBothRooms", PlayFlags)
bool FEFPSolve2_4Floor::RunTest(const FString&)
{
	// Through the first room's glass into its wooden floor (55) from 0° and 90°: both rooms drop 7 m.
	SolveLines(*this, 8, { { 0.f, 30.f, FVector(-0.05f, 6.15f, 0) }, { 90.f, 30.f, FVector(0, 6.15f, 0.2f) } });
	// Down through the roof between the grunts: glass (15), floor 2 (40), floor 1 (40) = 95.
	SolveLines(*this, 8, { { 0.f, 80.f, FVector(0, 9.9f, 0) } });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolveSideTowers, "EFP.Player.SolveThreeBuildingsInTwoMoves", PlayFlags)
bool FEFPSolveSideTowers::RunTest(const FString&)
{
	// 2026-11-26 (the user: three or more buildings from 1-3 on): 1-3..2-4 stand a stilt tower in front of the main
	// building and one behind. Two Normal moves from 0°: the main key's handoff line, then flat along z through the
	// middle (x 0, 3.2 m up) - the two towers' banded floors, 80 - and everyone is down.
	struct FCase { int32 Stage; FLine Main; };
	const FCase Cases[] = {
		{ 2, { 0.f, 12.f, FVector(-4.55f, 1.9f, 0) } }, { 3, { 0.f, 16.f, FVector(-2, 2.9f, 0) } },
		{ 5, { 0.f, 30.f, FVector(-0.05f, 3.15f, 0) } }, { 6, { 0.f, 30.f, FVector(0.8f, 11.15f, 0) } },
		{ 7, { 0.f, 16.f, FVector(-1.45f, 4.15f, 0) } }, { 8, { 0.f, 30.f, FVector(-0.05f, 6.15f, 0) } },
	};
	for (const FCase& C : Cases)
	{
		const FString Code = EFPStages::Get(C.Stage).Code;
		FEFPPlayWorld W(C.Stage);
		W.Step(0.6f);
		KickDown(W, C.Main);
		W.Step(9.f);
		const int32 AfterMain = W.Stage->RemainingTargets();
		TestEqual(*(Code + TEXT(": the main key leaves only the towers' guards")), Standing(W.Stage), 0);
		KickDown(W, { 0.f, 3.f, FVector(0, 3.2f, 0) });
		W.Step(8.f);
		TArray<FString> Left;
		for (const AEFPDamageableBody* B : W.Stage->GetBodies())
			if (const AEFPTarget* T = Cast<AEFPTarget>(B); T && !T->IsBroken()) Left.Add(T->GetActorNameOrLabel());
		AddInfo(FString::Printf(TEXT("%s: %d left after the main key, then along z: left %s"), *Code, AfterMain,
			Left.Num() ? *FString::Join(Left, TEXT(",")) : TEXT("none")));
		TestEqual(*(Code + TEXT(": both towers in the second move")), Left.Num(), 0);
	}
	return true;
}

namespace
{
	AActor* FindBody(const AEFPStage* Stage, const TCHAR* Label)
	{
		for (AEFPDamageableBody* B : Stage->GetBodies())
			if (IsValid(B) && !B->IsBroken() && B->GetActorNameOrLabel() == Label) return B;
		return nullptr;
	}

	FVector ToSpec(const AEFPStage* Stage, const FVector& World)
	{
		return EFP::ToUnity(Stage->GetActorTransform().InverseTransformPosition(World));
	}

	/**
	 * Steps until the plate has slid clear of a kick from Start along Dir (spec) by the time the kick gets to it: off
	 * the line by half the plate and the kick's radius, with a little to spare. Returns whether it came.
	 */
	bool WaitPlateClear(FEFPTestWorld& W, const AEFPBlock* Plate, const FVector& Start, const FVector& Dir)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const double Reach = FMath::Abs((ToSpec(W.Stage, Plate->GetMoverOrigin()) - Start) | Dir.GetSafeNormal()) / T.KickSpeed;
		const float Clear = 0.5f * Plate->GetSizeM().X + T.KickRadius + 0.3f;
		for (float S = 0.f; S < Plate->GetMoverPeriod() + 0.1f; S += 0.02f)
		{
			if (FMath::Abs(Plate->MoverOffsetAt(W.World->GetTimeSeconds() + Reach)) >= Clear) return true;
			W.Frame();
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_5, "EFP.Player.Solve1_5HeadAndWeaponInEitherOrderFromAnySide", PlayFlags)
bool FEFPSolve1_5::RunTest(const FString&)
{
	// 1-5 데몬 불 (2026-11-26): its weak points are its head and its weapon, one blow each, in either order. The head's
	// blow has to come through when the club is off it; the weapon's is a kick that meets the club. The part struck is
	// gone (its mesh hidden), and the demon goes down only when both are - from the front, and from the +X side once
	// it has turned to face it (v2).
	struct FCase { float Facing; EGaugeGrade Grade; bool bWeaponFirst; };
	for (const FCase& C : { FCase{ 0.f, EGaugeGrade::Perfect, false }, FCase{ 0.f, EGaugeGrade::Normal, true }, FCase{ 90.f, EGaugeGrade::Normal, false } })
	{
		FEFPPlayWorld W(4);
		W.Stage->SetFacing(C.Facing);
		W.Step(0.6f);
		const FString What = FString::Printf(TEXT("%s from %.0f°, %s first"), C.Grade == EGaugeGrade::Perfect ? TEXT("Perfect") : TEXT("Normal"), C.Facing,
			C.bWeaponFirst ? TEXT("weapon") : TEXT("head"));
		const FVector In = -W.Stage->FacingToSpec(FVector(0, 0, -1)); // from the side it faces, inwards
		AEFPTarget* Head = Cast<AEFPTarget>(FindBody(W.Stage, TEXT("WeakPoint_Head")));
		AEFPTarget* Weapon = Cast<AEFPTarget>(FindBody(W.Stage, TEXT("WeakPoint_Weapon")));
		const AEFPBlock* Club = Cast<AEFPBlock>(FindBody(W.Stage, TEXT("Club")));
		AEFPBoss* Boss = W.Stage->GetBoss();
		if (!TestNotNull(*(What + TEXT(": head")), Head) || !TestNotNull(*(What + TEXT(": weapon")), Weapon)
			|| !TestNotNull(*(What + TEXT(": club")), Club) || !TestNotNull(*(What + TEXT(": boss")), Boss)) return false;
		TestTrue(*(What + TEXT(": the club is a guard")), Club->IsGuard());
		TestTrue(*(What + TEXT(": the head is on the model")), Boss->IsPartShown(AEFPBoss::PartHead));
		TestTrue(*(What + TEXT(": the weapon is on the model")), Boss->IsPartShown(AEFPBoss::PartWeapon));
		for (int32 Blow = 1; Blow <= 2; Blow++)
		{
			const bool bAtWeapon = (Blow == 1) == C.bWeaponFirst;
			const FString Which = What + FString::Printf(TEXT(", blow %d at the %s"), Blow, bAtWeapon ? TEXT("weapon") : TEXT("head"));
			if (bAtWeapon)
			{
				// Straight at the haft's middle, where it is when the kick gets there (near enough: it is 1 m wide).
				const FVector Start = ToSpec(W.Stage, Weapon->GetActorLocation()) - In * 6.f;
				W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(Start), SpecDir(W.Stage, In), C.Grade, 1.f);
			}
			else
			{
				FVector Start = ToSpec(W.Stage, Head->GetActorLocation()) - In * 12.f;
				// (with the weapon gone there is no club before the head any more)
				if (!Boss->HasLostWeapon()) TestTrue(*(Which + TEXT(": the gap comes")), WaitPlateClear(W, Club, Start, In));
				Start = ToSpec(W.Stage, Head->GetActorLocation()) - In * 12.f; // (the head sways a little meanwhile)
				W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(Start), SpecDir(W.Stage, In), C.Grade, 1.f);
			}
			W.Step(1.8f);
			TestEqual(*(Which + TEXT(": the head's weak point")), FindBody(W.Stage, TEXT("WeakPoint_Head")) == nullptr, Boss->HasLostHead());
			TestEqual(*(Which + TEXT(": the head on the model")), Boss->IsPartShown(AEFPBoss::PartHead), !Boss->HasLostHead());
			TestEqual(*(Which + TEXT(": the weapon on the model")), Boss->IsPartShown(AEFPBoss::PartWeapon), !Boss->HasLostWeapon());
			if (Blow == 1)
			{
				TestEqual(*(Which + TEXT(": the weapon is struck off")), Boss->HasLostWeapon(), bAtWeapon);
				TestEqual(*(Which + TEXT(": the head is struck off")), Boss->HasLostHead(), !bAtWeapon);
				TestFalse(*(Which + TEXT(": it still stands")), Boss->IsDown());
				TestEqual(*(Which + TEXT(": one weak point left")), Standing(W.Stage), 1);
			}
		}
		TestNull(*(What + TEXT(": the head is gone")), FindBody(W.Stage, TEXT("WeakPoint_Head")));
		TestNull(*(What + TEXT(": the weapon is gone")), FindBody(W.Stage, TEXT("WeakPoint_Weapon")));
		TestEqual(*(What + TEXT(": nothing left standing")), Standing(W.Stage), 0);
		TestTrue(*(What + TEXT(": the demon is down")), Boss->IsDown());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve1_5Closed, "EFP.Player.Solve1_5TheClubStopsAKickAndBreaks", PlayFlags)
bool FEFPSolve1_5Closed::RunTest(const FString&)
{
	// The catch as it is since 2026-11-26: a Perfect kick that meets the club when it is right before the head still
	// stops on it - the head takes nothing - but the weapon is broken by it. And a part breaks on a whole blow only.
	FEFPPlayWorld W(4);
	W.Step(0.6f);
	const AEFPBlock* Club = Cast<AEFPBlock>(FindBody(W.Stage, TEXT("Club")));
	AEFPTarget* Head = Cast<AEFPTarget>(FindBody(W.Stage, TEXT("WeakPoint_Head")));
	AEFPBoss* Boss = W.Stage->GetBoss();
	if (!TestNotNull(TEXT("club"), Club) || !TestNotNull(TEXT("head"), Head) || !TestNotNull(TEXT("boss"), Boss)) return false;
	// A light blow does nothing to the head.
	Head->ApplyDamage(10.f, FVector::ForwardVector);
	TestNotNull(TEXT("a light blow leaves the head"), FindBody(W.Stage, TEXT("WeakPoint_Head")));
	// Wait for the club to be right before the head when the kick gets there.
	const FVector Start = ToSpec(W.Stage, Head->GetActorLocation()) - FVector(0, 0, 12);
	const double Reach = FMath::Abs((ToSpec(W.Stage, Club->GetMoverOrigin()) - Start).Z) / FEFPTuning::Get().KickSpeed;
	for (float S = 0.f; S < 6.f && FMath::Abs(Club->MoverOffsetAt(W.World->GetTimeSeconds() + Reach)) > 0.2f; S += 0.02f) W.Frame();
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(ToSpec(W.Stage, Head->GetActorLocation()) - FVector(0, 0, 12)), FVector::ForwardVector, EGaugeGrade::Perfect, 1.f);
	W.Step(1.f);
	TestNotNull(TEXT("the head stands"), FindBody(W.Stage, TEXT("WeakPoint_Head")));
	TestFalse(TEXT("the head is not struck off"), Boss->HasLostHead());
	TestTrue(TEXT("the weapon is struck off"), Boss->HasLostWeapon());
	TestNull(TEXT("its weak point is gone"), FindBody(W.Stage, TEXT("WeakPoint_Weapon")));
	TestFalse(TEXT("the demon still stands"), Boss->IsDown());
	// The head's blow then brings it down.
	Head->ApplyDamage(1e6f, FVector::ForwardVector);
	TestNull(TEXT("a whole blow breaks the head"), FindBody(W.Stage, TEXT("WeakPoint_Head")));
	TestTrue(TEXT("and the demon is down"), Boss->IsDown());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSolve2_5, "EFP.Player.Solve2_5BridgeFromTheFrontHullFromBehind", PlayFlags)
bool FEFPSolve2_5::RunTest(const FString&)
{
	// 2-5 강습 상륙함: from the 0° window the bridge's two weak points in one level line through its glass (15 + 50 + 50 =
	// 115: Good from 40 m); from the 180° window the hull's, through the gap behind its plate (since 11-27 a kick needs
	// 240 to break stone, so even Perfect waits for the gap).
	for (const EGaugeGrade G : { EGaugeGrade::Perfect, EGaugeGrade::Normal })
	{
		FEFPPlayWorld W(9);
		W.Step(0.6f);
		const TCHAR* What = G == EGaugeGrade::Perfect ? TEXT("Perfect") : TEXT("Normal");
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(6, 9.2f, -6)), FVector::ForwardVector, EGaugeGrade::Good, 1.f);
		W.Step(1.5f);
		TestEqual(*FString::Printf(TEXT("%s run: the bridge's two in one line"), What), Standing(W.Stage), 1);
		AActor* Hull = FindBody(W.Stage, TEXT("WeakPoint_Hull"));
		const AEFPBlock* Plate = Cast<AEFPBlock>(FindBody(W.Stage, TEXT("Armor_Hull")));
		if (!TestNotNull(TEXT("hull weak point"), Hull) || !TestNotNull(TEXT("hull plate"), Plate)) return false;
		const FVector In(0, 0, -1), At = ToSpec(W.Stage, Hull->GetActorLocation()), Start = At - In * 12.f;
		TestTrue(TEXT("the hull gap comes"), WaitPlateClear(W, Plate, Start, In));
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(Start), SpecDir(W.Stage, In), G, 1.f);
		W.Step(1.5f);
		TestEqual(*FString::Printf(TEXT("%s: the hull weak point from behind"), What), Standing(W.Stage), 0);
	}
	// Normal on the bridge line (100) gets one of the two, not both.
	FEFPPlayWorld W(9);
	W.Step(0.6f);
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(6, 9.2f, -6)), FVector::ForwardVector, EGaugeGrade::Normal, 1.f);
	W.Step(1.5f);
	TestEqual(TEXT("Normal on the bridge: one of the two"), Standing(W.Stage), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGlideContactEnds, "EFP.Player.GlidingIntoTheStructureEndsTheAttempt", PlayFlags)
bool FEFPGlideContactEnds::RunTest(const FString&)
{
	FEFPPlayWorld W(0);
	int32 Collided = 0;
	W.Trooper->OnAttemptEnded.AddLambda([&](EEFPAttemptEnd R) { if (R == EEFPAttemptEnd::Collided) Collided++; });
	W.Trooper->BeginReady();
	W.Trooper->DebugPressGauge(0.f);
	if (!TestTrue(TEXT("airborne"), W.StepUntil(6.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Gliding; }))) return false;
	// Dive hard all the way: it hits the island or the structure before reaching it, and the attempt ends there.
	W.Trooper->SetSteer(FVector2D(0, 1));
	TestTrue(TEXT("attempt ends"), W.StepUntil(20.f, [&] { return W.Trooper->GetState() == EEFPPlayerState::Done; }));
	TestEqual(TEXT("by contact"), Collided, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPHitstopPause, "EFP.Player.KickHitstopHoldsTheWorldBriefly", PlayFlags)
bool FEFPHitstopPause::RunTest(const FString&)
{
	FEFPPlayWorld W(0);
	W.Step(0.6f);
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, EGaugeGrade::Normal, 1.f);
	UEFPKickComponent* K = W.Trooper->GetKick();
	if (!TestTrue(TEXT("hitstop on the first contact"), W.StepUntil(0.3f, [&] { return W.World->IsPaused(); }))) return false;
	// Held: game time, physics and the kick stand still.
	const double GameT = W.World->GetTimeSeconds();
	const FVector At = K->GetCenter();
	W.Frame();
	W.Frame();
	TestEqual(TEXT("game time held"), W.World->GetTimeSeconds(), GameT);
	TestTrue(TEXT("kick held"), K->GetCenter().Equals(At, 0.01));
	// 0.08 s of real time later it runs again.
	TestTrue(TEXT("released"), W.StepUntil(0.2f, [&] { return !W.World->IsPaused(); }));
	W.Frame();
	TestTrue(TEXT("kick moves on"), !K->IsActive() || !K->GetCenter().Equals(At, 1.0));
	return true;
}

// The hit by the grade (2026-11-25, docs/타격감보고서.md 1순위): the same kick holds the world longer the better the
// gauge (KickHitstop), and only Perfect plays the low drop under the boom (KickSub). The pause is presentation only:
// where the kick goes and what it breaks are the grade's power alone.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPHitstopByGrade, "EFP.Player.KickHitFeelsStrongerTheBetterTheGrade", PlayFlags)
bool FEFPHitstopByGrade::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	float Held[3] = {};
	float Rumble[3] = {};
	for (const EGaugeGrade G : { EGaugeGrade::Normal, EGaugeGrade::Good, EGaugeGrade::Perfect })
	{
		FEFPPlayWorld W(0);
		W.Step(0.6f);
		UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
		if (!TestNotNull(TEXT("time"), Time)) return false;
		Time->PeakRumbleIntensity = 0.f;
		const int32 SubsBefore = EFPSound::PlayCount(EEFPSfx::KickSub);
		W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, G, 1.f);
		TestEqual(TEXT("the kick knows its grade"), (int32)W.Trooper->GetKick()->GetGrade(), (int32)G);
		if (!TestTrue(TEXT("hitstop on the first contact"), W.StepUntil(0.3f, [&] { return W.World->IsPaused(); }))) return false;
		// The first hold, in real time (one 0.02 s frame each).
		while (W.World->IsPaused() && Held[(int32)G] < 1.f) { W.Frame(); Held[(int32)G] += 0.02f; }
		TestNearlyEqual(*FString::Printf(TEXT("grade %d holds about its KickHitstop"), (int32)G), Held[(int32)G], T.KickHitstop[(int32)G], 0.021f);
		TestEqual(*FString::Printf(TEXT("grade %d: low drop only on Perfect"), (int32)G),
			EFPSound::PlayCount(EEFPSfx::KickSub) - SubsBefore, G == EGaugeGrade::Perfect ? 1 : 0);
		Rumble[(int32)G] = Time->PeakRumbleIntensity;
		TestEqual(*FString::Printf(TEXT("grade %d: impact frame at the hit only on Good and Perfect"), (int32)G),
			W.Trooper->GetKick()->GetHitBlasts(), G == EGaugeGrade::Normal ? 0 : 1);
	}
	TestTrue(TEXT("hold: Normal < Good < Perfect"), Held[0] < Held[1] && Held[1] < Held[2]);
	TestTrue(*FString::Printf(TEXT("rumble: Normal < Good < Perfect (%.2f %.2f %.2f)"), Rumble[0], Rumble[1], Rumble[2]),
		Rumble[0] > 0.f && Rumble[0] < Rumble[1] && Rumble[1] < Rumble[2]);
	TestNearlyEqual(TEXT("a Perfect kick rumbles full"), Rumble[2], 1.f, 0.01f);
	return true;
}

// The shake as trauma (2026-11-25, 3순위): hits add trauma up to 1, it drains linearly in real time, the shake is
// trauma², and the camera's turn stays within its limits.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTraumaShake, "EFP.Player.ShakeIsTraumaSquaredDrainingInRealTime", PlayFlags)
bool FEFPTraumaShake::RunTest(const FString&)
{
	FEFPTrauma Tr;
	Tr.Add(0.5f, 10.0);
	TestNearlyEqual(TEXT("shake = trauma²"), Tr.Shake(), 0.25f, 1e-4f);
	Tr.Drain(10.3, 1.f);
	TestNearlyEqual(TEXT("drained 0.3 in 0.3 s"), Tr.Trauma, 0.2f, 1e-4f);
	Tr.Add(2.f, 10.3);
	TestNearlyEqual(TEXT("capped at 1"), Tr.Trauma, 1.f, 1e-4f);
	float MaxTurn = 0.f;
	for (int32 I = 0; I < 200; I++)
	{
		FRotator R;
		FVector O;
		Tr.Sample(10.3 + I * 0.01, 6.f, 4.f, 10.f, 15.f, R, O);
		MaxTurn = FMath::Max(MaxTurn, FMath::Max(FMath::Abs(R.Pitch), FMath::Abs(R.Yaw)));
		TestTrue(TEXT("roll within 4°"), FMath::Abs(R.Roll) <= 4.f + 1e-3f);
		TestTrue(TEXT("offset within 10 per axis"), O.GetAbsMax() <= 10.f + 1e-3f);
	}
	TestTrue(*FString::Printf(TEXT("it turns (%.2f°) within 6°"), MaxTurn), MaxTurn > 0.5f && MaxTurn <= 6.f + 1e-3f);
	Tr.Drain(20.0, 1.f);
	FRotator R;
	FVector O;
	Tr.Sample(20.0, 6.f, 4.f, 10.f, 15.f, R, O);
	TestTrue(TEXT("still once drained"), R.IsNearlyZero() && O.IsNearlyZero());
	return true;
}

// The collapse is heard (2026-11-25, 2순위): 1-1 with a Good kick through both posts brings the storeys down on
// everyone - every block that breaks plays its material's break, every villain a kill, and the lot one collapse rumble.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPBreakSounds, "EFP.Player.BreaksKillsAndTheCollapseAreHeard", PlayFlags)
bool FEFPBreakSounds::RunTest(const FString&)
{
	auto Breaks = [] { return EFPSound::PlayCount(EEFPSfx::BreakGlass) + EFPSound::PlayCount(EEFPSfx::BreakWood) + EFPSound::PlayCount(EEFPSfx::BreakStone); };
	TestTrue(TEXT("break takes found"), EFPSound::NumTakes(EEFPSfx::BreakGlass) > 0 && EFPSound::NumTakes(EEFPSfx::BreakWood) > 0
		&& EFPSound::NumTakes(EEFPSfx::BreakStone) > 0);
	TestTrue(TEXT("kill, blast, collapse takes found"), EFPSound::NumTakes(EEFPSfx::Kill) > 0 && EFPSound::NumTakes(EEFPSfx::Blast) > 0
		&& EFPSound::NumTakes(EEFPSfx::Collapse) > 0);
	FEFPPlayWorld W(0);
	W.Step(0.6f);
	int32 BrokenBlocks = 0, Killed = 0;
	W.Stage->OnBlockBroken.AddLambda([&](AEFPBlock*) { BrokenBlocks++; });
	W.Stage->OnTargetKilled.AddLambda([&](AEFPTarget*) { Killed++; });
	const int32 Breaks0 = Breaks(), Kills0 = EFPSound::PlayCount(EEFPSfx::Kill);
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, EGaugeGrade::Good, 0.7f);
	W.Step(7.4f);
	TestEqual(TEXT("everyone came down"), Standing(W.Stage), 0);
	TestTrue(TEXT("villains died"), Killed > 0);
	TestTrue(*FString::Printf(TEXT("a break heard for each broken block (%d heard, %d+ broken)"), Breaks() - Breaks0, BrokenBlocks),
		BrokenBlocks >= 2 && Breaks() - Breaks0 >= BrokenBlocks);
	TestEqual(TEXT("a kill heard for each villain"), EFPSound::PlayCount(EEFPSfx::Kill) - Kills0, Killed);
	TestTrue(TEXT("the collapse rumbled"), W.Stage->GetCollapseCount() >= 1);
	return true;
}

// The screen shake setting (2026-11-26, H): it scales the camera's share of a shake and of the katana's snap, never
// the pad's rumble; and the kick's view shake is kept for the better grades while its rumble is as it was.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPShakeSetting, "EFP.Player.ShakeSettingScalesTheViewNotTheRumble", PlayFlags)
bool FEFPShakeSetting::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPPlayWorld W(0);
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
	if (!TestNotNull(TEXT("time"), Time)) return false;
	float Amp = -1.f, Snap = -1.f;
	Time->OnShake.AddLambda([&](float A, float) { Amp = A; });
	Time->OnSnap.AddLambda([&](FVector2D, float Deg, float) { Snap = Deg; });
	Time->Shake(1.f);
	const float Full = Amp, RumbleFull = Time->LastRumbleIntensity;
	TestTrue(TEXT("full: the spec's shake"), Full > 0.f && RumbleFull > 0.f);
	Time->ViewShakeScale = 0.5f;
	Time->Shake(1.f);
	Time->Snap(FVector2D(1, 0), 7.f, 0.1f);
	TestNearlyEqual(TEXT("half the shake"), Amp, Full * 0.5f, 1e-4f);
	TestNearlyEqual(TEXT("half the snap"), Snap, 3.5f, 1e-4f);
	TestNearlyEqual(TEXT("the rumble as it was"), Time->LastRumbleIntensity, RumbleFull, 1e-4f);
	Time->ViewShakeScale = 0.f;
	Time->Shake(1.f);
	TestEqual(TEXT("off: nothing on the view"), Amp, 0.f);
	TestNearlyEqual(TEXT("off: the rumble still"), Time->LastRumbleIntensity, RumbleFull, 1e-4f);
	TestTrue(TEXT("view shake: Normal < Good < Perfect, Normal under half of Perfect"),
		T.KickShake[0] < T.KickShake[1] && T.KickShake[1] < T.KickShake[2] && T.KickShake[0] < 0.5f * T.KickShake[2]);
	return true;
}

// What the kick stops in without breaking it shakes in place through the hitstop (2026-11-26): its look only - the
// body the physics goes by is not moved - and the look is back exactly where it was afterwards.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPStruckJolt, "EFP.Player.ABlockTheKickStopsInShakesInPlaceAndComesBack", PlayFlags)
bool FEFPStruckJolt::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	{
		FEFPPlayWorld W(0);
		W.Step(0.6f);
		UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
		AEFPBlock* Block = nullptr;
		for (AEFPDamageableBody* B : W.Stage->GetBodies())
			if (AEFPBlock* K = Cast<AEFPBlock>(B); K && K->GetLook() && !Block) Block = K;
		if (!TestNotNull(TEXT("time"), Time) || !TestNotNull(TEXT("a block with a look"), Block)) return false;
		UStaticMeshComponent* Look = Block->GetLook();
		const FVector Rel = Look->GetRelativeLocation(), At = Look->GetComponentLocation(), Body = Block->GetActorLocation();
		Time->Jolt(Block, FVector::ForwardVector, 5.f, 0.1f);
		TestTrue(TEXT("jolting"), Time->IsJolting());
		TestNearlyEqual(TEXT("driven in 5 cm along the blow"), (float)(Look->GetComponentLocation() - At).X, 5.f, 0.01f);
		TestTrue(TEXT("the body itself not moved"), Block->GetActorLocation().Equals(Body, 1e-4));
		W.Frame();
		TestTrue(TEXT("then the other way, less"), (Look->GetComponentLocation() - At).X < 0.0 && (Look->GetComponentLocation() - At).X > -5.0);
		W.Step(0.12f);
		TestFalse(TEXT("over with the hitstop"), Time->IsJolting());
		TestTrue(TEXT("the look back where it was"), Look->GetRelativeLocation().Equals(Rel, 1e-6));
	}
	// In play: 1-1 from the ground, a Normal kick breaks the first post and stops in the second (Solve1_1Catch).
	FEFPPlayWorld W(0);
	W.Step(0.6f);
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
	const int32 Jolts0 = Time->JoltCount;
	W.Trooper->DebugKickFrom(W.Stage->SpecToWorld(FVector(-1.5f, 2, -6)), FVector::ForwardVector, EGaugeGrade::Normal, 0.7f);
	if (!TestTrue(TEXT("the kick stops in the post"), W.StepUntil(1.f, [&] { return W.Trooper->GetKick()->GetBodiesShoved() == 1; }))) return false;
	TestEqual(TEXT("the post it stopped in jolts"), Time->JoltCount - Jolts0, 1);
	TestTrue(TEXT("through that stop's hitstop"), Time->IsJolting() && W.World->IsPaused());
	W.Step(T.KickHitstop[0] + 0.06f);
	TestFalse(TEXT("and is done when the world runs again"), Time->IsJolting() || W.World->IsPaused());
	return true;
}

// A chain of kills climbs (2026-11-26): each kill within KillChainWindow of the one before is a step further along
// (its thump KillChainPitch higher); one on its own starts over.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKillChain, "EFP.Player.KillsCloseTogetherClimbAChain", PlayFlags)
bool FEFPKillChain::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPPlayWorld W(0);
	AEFPTarget* A = W.AddTarget(ETargetKind::Grunt, FVector(12, 0, 0), TEXT("ChainA"));
	AEFPTarget* B = W.AddTarget(ETargetKind::Grunt, FVector(14, 0, 0), TEXT("ChainB"));
	AEFPTarget* C = W.AddTarget(ETargetKind::Grunt, FVector(16, 0, 0), TEXT("ChainC"));
	W.Step(0.6f);
	const int32 Kills0 = EFPSound::PlayCount(EEFPSfx::Kill);
	A->ApplyDamage(1e6f, FVector::ForwardVector);
	TestEqual(TEXT("the first stands alone"), W.Stage->GetKillChain(), 0);
	W.Step(0.2f);
	B->ApplyDamage(1e6f, FVector::ForwardVector);
	TestEqual(TEXT("the next one soon after: a step up"), W.Stage->GetKillChain(), 1);
	W.Step(T.KillChainWindow + 0.2f);
	C->ApplyDamage(1e6f, FVector::ForwardVector);
	TestEqual(TEXT("one long after starts over"), W.Stage->GetKillChain(), 0);
	TestEqual(TEXT("each heard"), EFPSound::PlayCount(EEFPSfx::Kill) - Kills0, 3);
	return true;
}



// The character select (2026-11-24): every playable character has its body, every clip the game plays retargeted onto
// it (Tools/Anim/retarget_trooper_to_characters.py), a KatanaGrip socket and a root bone the game can hold still; put
// on in play it stands at its own height, runs its own clips and has the sword in its fist.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPCharacters, "EFP.Player.EveryCharacterHasItsBodyClipsAndGrip", PlayFlags)
bool FEFPCharacters::RunTest(const FString& Parameters)
{
	static const TCHAR* const Clips[] = {
		TEXT("M_Idle_Anim"), TEXT("AS_Trooper_IdleKick"), TEXT("AS_Trooper_IdleKatana"), TEXT("Jump_Anim"), TEXT("Sprint_Anim"),
		TEXT("Spin_Anim"), TEXT("Dive_Forward_A_Anim"), TEXT("Dive_Downward_A_Anim"), TEXT("Dive_Upward_A_Anim"),
		TEXT("AS_Trooper_KickStart"), TEXT("AS_Trooper_KickHold"), TEXT("Fall_Loop_A_Anim"), TEXT("Hit_Anim"),
		TEXT("Land_Recovery_1A_Anim"), TEXT("AS_Trooper_Charge"), TEXT("GASP_Sprint_Loop_F"), TEXT("Dash_Forward_A_Anim"),
		TEXT("Dash_Start__Forward_Anim"), TEXT("AS_Trooper_Slash"), TEXT("AS_Trooper_AirDodge"), TEXT("AS_Trooper_AirStrikeStart"),
		TEXT("AS_Trooper_AirStrikeLoop"), TEXT("AS_Trooper_AirStrikeEnd"), TEXT("AS_Trooper_AirCombo"), TEXT("AS_Trooper_SwordIdle"),
		TEXT("AS_Trooper_SwordChargeStart"), TEXT("AS_Trooper_SwordChargeLoop"), TEXT("AS_Trooper_SwordRun"),
	};
	TestTrue(TEXT("Grandma, Ryu and RyuPerf"), EFPAssets::NumCharacters() >= 3);
	// The select offers Grandma and RyuPerf (Ryu taken out of it, the user 2026-11-29; she still plays by -EFPCharacter),
	// each with her seated clips for the carriage's bench (Tools/Anim/make_seat_clips.py).
	TestEqual(TEXT("two on the select"), EFPAssets::NumSelectable(), 2);
	TestEqual(TEXT("Ryu is not offered"), EFPAssets::SelectSlotOf(EFPAssets::FindCharacter(TEXT("Ryu"))), (int32)INDEX_NONE);
	for (int32 Slot = 0; Slot < EFPAssets::NumSelectable(); Slot++)
	{
		const int32 I = EFPAssets::SelectableCharacter(Slot);
		TestEqual(FString::Printf(TEXT("%s is slot %d"), EFPAssets::Character(I).Id, Slot), EFPAssets::SelectSlotOf(I), Slot);
		for (const TCHAR* Name : { TEXT("AS_Sit_Idle"), TEXT("AS_Sit_Show") })
		{
			const UAnimSequence* A = EFPAssets::CharacterAnim(I, Name);
			const USkeletalMesh* Mesh = EFPAssets::CharacterMesh(I);
			if (TestNotNull(FString::Printf(TEXT("%s %s"), EFPAssets::Character(I).Id, Name), A) && Mesh)
				TestTrue(FString::Printf(TEXT("%s %s on its skeleton"), EFPAssets::Character(I).Id, Name), A->GetSkeleton() == Mesh->GetSkeleton());
		}
	}
	FEFPPlayWorld W(0);
	for (int32 I = 0; I < EFPAssets::NumCharacters(); I++)
	{
		const EFPAssets::FCharacterDef& C = EFPAssets::Character(I);
		TestEqual(FString::Printf(TEXT("%s found by id"), C.Id), EFPAssets::FindCharacter(FString(C.Id).ToLower()), I);
		USkeletalMesh* Mesh = EFPAssets::CharacterMesh(I);
		if (!TestNotNull(FString::Printf(TEXT("%s body"), C.Id), Mesh)) continue;
		for (const TCHAR* Name : Clips)
		{
			const UAnimSequence* A = EFPAssets::CharacterAnim(I, Name);
			if (TestNotNull(FString::Printf(TEXT("%s %s"), C.Id, Name), A))
				TestTrue(FString::Printf(TEXT("%s %s on its skeleton"), C.Id, Name), A->GetSkeleton() == Mesh->GetSkeleton());
		}
		TestNotNull(FString::Printf(TEXT("%s KatanaGrip socket"), C.Id), Mesh->FindSocket(EFPAssets::KatanaGripSocket()));
		const FTransform Root = Mesh->GetRefSkeleton().GetRefBonePose()[0];
		TestTrue(FString::Printf(TEXT("%s root bone: no turn, no scale"), C.Id),
			Root.GetRotation().IsIdentity(1e-3) && Root.GetScale3D().Equals(FVector::OneVector, 1e-3));

		W.Trooper->SetCharacter(I);
		W.Trooper->SetWeapon(EEFPWeapon::Katana);
		W.Frame();
		W.Frame();
		USkeletalMeshComponent* Body = W.Trooper->GetModel();
		TestTrue(FString::Printf(TEXT("%s put on"), C.Id), Body->GetSkeletalMeshAsset() == Mesh && W.Trooper->GetCharacter() == I);
		TestNotNull(FString::Printf(TEXT("%s anim instance"), C.Id), W.Trooper->GetTrooperAnim());
		const double Head = (Body->GetSocketLocation(TEXT("head")) - W.Trooper->GetFeet()).Z;
		TestTrue(FString::Printf(TEXT("%s stands, head %.0f cm up"), C.Id, Head), Head > 100.0 && Head < 200.0);
		const double Grip = FVector::Dist(Body->GetSocketLocation(EFPAssets::KatanaGripSocket()), Body->GetSocketLocation(TEXT("hand_r")));
		TestTrue(FString::Printf(TEXT("%s sword in the fist (%.1f cm from the hand)"), C.Id, Grip), Grip < 16.0);
	}
	W.Trooper->SetCharacter(0);
	return true;
}

#endif
