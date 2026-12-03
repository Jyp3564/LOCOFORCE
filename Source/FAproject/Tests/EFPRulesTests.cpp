// Unit rules (no world): ports of the Unity EditMode tests (AltitudeTests, DamageMathTests, (ScoreMathTests went with the stars, 2026-11-26),
// ConvexSlicerTests) plus the stage table. Run: Automation RunTests EFP.Rules

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Core/DamageMath.h"
#include "Core/EFPGrowth.h"
#include "Core/ConvexSlicer.h"
#include "Core/EFPTuning.h"
#include "Stage/EFPStageData.h"
#include "Game/EFPRecords.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext
		| EAutomationTestFlags::EngineFilter;

	float Alt(float A) { return EFPDamageMath::AltitudeMultiplier(A, 0.7f, 40.f, 80.f, 1.5f); }
}

// ----- Altitude: ×0.7 at ground level, ×1 at 40 m, ×1.5 from 80 m -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeGround, "EFP.Rules.Altitude.GroundLevelIsWeakest", Flags)
bool FEFPAltitudeGround::RunTest(const FString&) { TestNearlyEqual(TEXT("0 m"), Alt(0.f), 0.7f, 1e-4f); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeNeutral, "EFP.Rules.Altitude.NeutralHeightIsOne", Flags)
bool FEFPAltitudeNeutral::RunTest(const FString&) { TestNearlyEqual(TEXT("40 m"), Alt(40.f), 1.f, 1e-4f); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeHalfway, "EFP.Rules.Altitude.HalfwayUpIsBetween", Flags)
bool FEFPAltitudeHalfway::RunTest(const FString&) { TestNearlyEqual(TEXT("60 m"), Alt(60.f), 1.25f, 1e-4f); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeHigh, "EFP.Rules.Altitude.HighUpIsCapped", Flags)
bool FEFPAltitudeHigh::RunTest(const FString&) { TestNearlyEqual(TEXT("120 m"), Alt(120.f), 1.5f, 1e-4f); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeBelow, "EFP.Rules.Altitude.BelowZeroIsTheFloor", Flags)
bool FEFPAltitudeBelow::RunTest(const FString&) { TestNearlyEqual(TEXT("-3 m"), Alt(-3.f), 0.7f, 1e-4f); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAltitudeMonotonic, "EFP.Rules.Altitude.ClimbingNeverWeakens", Flags)
bool FEFPAltitudeMonotonic::RunTest(const FString&)
{
	float Last = 0.f;
	for (float A = 0.f; A <= 100.f; A += 0.5f)
	{
		const float M = Alt(A);
		if (!TestTrue(FString::Printf(TEXT("%.1f m"), A), M >= Last)) return false;
		Last = M;
	}
	TestNearlyEqual(TEXT("tuning wrapper"), FEFPTuning::Get().AltitudeMultiplier(60.f), 1.25f, 1e-4f);
	return true;
}

// ----- Damage -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPCollisionThreshold, "EFP.Rules.Damage.CollisionNoneAtOrBelowThreshold", Flags)
bool FEFPCollisionThreshold::RunTest(const FString&)
{
	TestEqual(TEXT("at"), EFPDamageMath::CollisionDamage(120.f, 120.f, 0.1f), 0.f);
	TestEqual(TEXT("below"), EFPDamageMath::CollisionDamage(50.f, 120.f, 0.1f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPCollisionStoneOnWood, "EFP.Rules.Damage.StoneDropOnWoodBreaks", Flags)
bool FEFPCollisionStoneOnWood::RunTest(const FString&)
{
	// Impulse ~920 on wood (threshold 120) -> 80 damage, wood durability 40.
	TestNearlyEqual(TEXT("damage"), EFPDamageMath::CollisionDamage(920.f, 120.f, 0.1f), 80.f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPAreaFalloff, "EFP.Rules.Damage.AreaLinearFalloff", Flags)
bool FEFPAreaFalloff::RunTest(const FString&)
{
	TestNearlyEqual(TEXT("centre"), EFPDamageMath::AreaDamage(100.f, 0.f, 5.f), 100.f, 0.001f);
	TestNearlyEqual(TEXT("half"), EFPDamageMath::AreaDamage(100.f, 2.5f, 5.f), 50.f, 0.001f);
	TestEqual(TEXT("edge"), EFPDamageMath::AreaDamage(100.f, 5.f, 5.f), 0.f);
	TestEqual(TEXT("outside"), EFPDamageMath::AreaDamage(100.f, 6.f, 5.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickPerfect, "EFP.Rules.Damage.KickPerfectPiercesStoneWoodGlass", Flags)
bool FEFPKickPerfect::RunTest(const FString&)
{
	float Power = 150.f;
	for (float D : { 90.f, 40.f, 15.f })
	{
		const EFPDamageMath::FKickHit H = EFPDamageMath::ResolveKick(Power, D);
		TestTrue(TEXT("destroyed"), H.bDestroyed);
		Power = H.PowerLeft;
	}
	TestNearlyEqual(TEXT("left"), Power, 5.f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickNormal, "EFP.Rules.Damage.KickNormalPiercesTwoWoodAndGlass", Flags)
bool FEFPKickNormal::RunTest(const FString&)
{
	float Power = 100.f;
	for (float D : { 40.f, 40.f, 15.f }) Power = EFPDamageMath::ResolveKick(Power, D).PowerLeft;
	TestNearlyEqual(TEXT("left"), Power, 5.f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickShort, "EFP.Rules.Damage.KickStopsWhenPowerShort", Flags)
bool FEFPKickShort::RunTest(const FString&)
{
	const EFPDamageMath::FKickHit H = EFPDamageMath::ResolveKick(30.f, 40.f);
	TestFalse(TEXT("destroyed"), H.bDestroyed);
	TestEqual(TEXT("left"), H.PowerLeft, 0.f);
	TestEqual(TEXT("dealt"), H.DamageDealt, 30.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGaugeGrades, "EFP.Rules.Damage.GaugeGradeBoundaries", Flags)
bool FEFPGaugeGrades::RunTest(const FString&)
{
	const TPair<float, EGaugeGrade> Cases[] = {
		{ 0.f, EGaugeGrade::Normal }, { 0.69f, EGaugeGrade::Normal }, { 0.7f, EGaugeGrade::Good },
		{ 0.89f, EGaugeGrade::Good }, { 0.9f, EGaugeGrade::Perfect }, { 1.f, EGaugeGrade::Perfect },
	};
	for (const auto& C : Cases)
		TestEqual(FString::Printf(TEXT("%.2f"), C.Key), (int32)EFPDamageMath::GaugeGradeFor(C.Key, 0.7f, 0.9f), (int32)C.Value);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGaugePingPong, "EFP.Rules.Damage.GaugeSwingsBackAndForth", Flags)
bool FEFPGaugePingPong::RunTest(const FString&)
{
	TestNearlyEqual(TEXT("start"), EFPDamageMath::GaugePingPong(0.f, 0.9f), 0.f, 0.001f);
	TestNearlyEqual(TEXT("half way up"), EFPDamageMath::GaugePingPong(0.45f, 0.9f), 0.5f, 0.001f);
	TestNearlyEqual(TEXT("top"), EFPDamageMath::GaugePingPong(0.9f, 0.9f), 1.f, 0.001f);
	TestNearlyEqual(TEXT("half way down"), EFPDamageMath::GaugePingPong(1.35f, 0.9f), 0.5f, 0.001f);
	TestNearlyEqual(TEXT("bottom again"), EFPDamageMath::GaugePingPong(1.8f, 0.9f), 0.f, 0.001f);
	TestNearlyEqual(TEXT("second climb"), EFPDamageMath::GaugePingPong(2.25f, 0.9f), 0.5f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGaugeValue, "EFP.Rules.Damage.GaugeValueIsDistanceOverZone", Flags)
bool FEFPGaugeValue::RunTest(const FString&)
{
	TestNearlyEqual(TEXT("half"), EFPDamageMath::GaugeValue(8.f, 16.f), 0.5f, 0.001f);
	TestEqual(TEXT("over"), EFPDamageMath::GaugeValue(20.f, 16.f), 1.f);
	TestEqual(TEXT("under"), EFPDamageMath::GaugeValue(-3.f, 16.f), 0.f);
	return true;
}

// ----- Convex slicing -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSliceBox, "EFP.Rules.Slicer.BoxHasUnitVolumeAndOutwardFaces", Flags)
bool FEFPSliceBox::RunTest(const FString&)
{
	const FEFPPolyhedron Box = EFPConvexSlicer::Box(FVector::ZeroVector, FVector::OneVector);
	TestNearlyEqual(TEXT("volume"), EFPConvexSlicer::Volume(Box), 1.0, 1e-4);
	for (const FEFPPolygon& F : Box)
	{
		FVector C = FVector::ZeroVector;
		for (const FVector& P : F) C += P;
		C /= F.Num();
		TestTrue(TEXT("face normal points out"), FVector::DotProduct(EFPConvexSlicer::FaceNormal(F), C) > 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSliceDiagonal, "EFP.Rules.Slicer.DiagonalCutSplitsCubeInHalf", Flags)
bool FEFPSliceDiagonal::RunTest(const FString&)
{
	const FEFPPolyhedron Box = EFPConvexSlicer::Box(FVector::ZeroVector, FVector::OneVector);
	const FEFPPlane Plane(FVector(1, 1, 0), FVector::ZeroVector);
	FEFPPolyhedron Pos, Neg;
	FEFPPolygon Cut;
	if (!TestTrue(TEXT("cuts"), EFPConvexSlicer::Slice(Box, Plane, Pos, Neg, Cut))) return false;
	TestNearlyEqual(TEXT("positive"), EFPConvexSlicer::Volume(Pos), 0.5, 1e-4);
	TestNearlyEqual(TEXT("negative"), EFPConvexSlicer::Volume(Neg), 0.5, 1e-4);
	TestEqual(TEXT("rectangular cut face"), Cut.Num(), 4);
	for (const FEFPPolygon& F : Pos) for (const FVector& P : F) TestTrue(TEXT("pos side"), Plane.Distance(P) >= -1e-4);
	for (const FEFPPolygon& F : Neg) for (const FVector& P : F) TestTrue(TEXT("neg side"), Plane.Distance(P) <= 1e-4);
	TestTrue(TEXT("pos cap faces away"), FVector::DotProduct(EFPConvexSlicer::FaceNormal(Pos.Last()), Plane.N) < 0.0);
	TestTrue(TEXT("neg cap faces away"), FVector::DotProduct(EFPConvexSlicer::FaceNormal(Neg.Last()), Plane.N) > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSliceOffCentre, "EFP.Rules.Slicer.OffCentreCutKeepsVolumeAndCutsAgain", Flags)
bool FEFPSliceOffCentre::RunTest(const FString&)
{
	const FEFPPolyhedron Box = EFPConvexSlicer::Box(FVector(0.2, 0, 0), FVector(1, 3, 1));
	const FEFPPlane Plane(FVector(0.6, 0.8, 0.1), FVector(0.1, 0.4, 0));
	FEFPPolyhedron Pos, Neg, A, B;
	FEFPPolygon Cut;
	if (!TestTrue(TEXT("cuts"), EFPConvexSlicer::Slice(Box, Plane, Pos, Neg, Cut))) return false;
	TestNearlyEqual(TEXT("sum"), EFPConvexSlicer::Volume(Pos) + EFPConvexSlicer::Volume(Neg), 3.0, 1e-3);
	const double Before = EFPConvexSlicer::Volume(Pos);
	if (!TestTrue(TEXT("cuts again"), EFPConvexSlicer::Slice(Pos, FEFPPlane(FVector(-0.7, 0.7, 0), FVector(0.2, 1, 0)), A, B, Cut))) return false;
	TestNearlyEqual(TEXT("sum again"), EFPConvexSlicer::Volume(A) + EFPConvexSlicer::Volume(B), Before, 1e-3);
	// Every piece stays closed with outward faces.
	const FVector Ca = EFPConvexSlicer::Centroid(A);
	for (const FEFPPolygon& F : A)
	{
		FVector C = FVector::ZeroVector;
		for (const FVector& P : F) C += P;
		C /= F.Num();
		TestTrue(TEXT("piece face points out"), FVector::DotProduct(EFPConvexSlicer::FaceNormal(F), C - Ca) > 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSliceMiss, "EFP.Rules.Slicer.PlaneMissingTheBoxReturnsFalse", Flags)
bool FEFPSliceMiss::RunTest(const FString&)
{
	FEFPPolyhedron Pos, Neg;
	FEFPPolygon Cut;
	TestFalse(TEXT("miss"), EFPConvexSlicer::Slice(EFPConvexSlicer::Box(FVector::ZeroVector, FVector::OneVector),
		FEFPPlane(FVector::UpVector, FVector(0, 0, 2)), Pos, Neg, Cut));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPBladeAxes, "EFP.Rules.Slicer.BladeAxesAreAFixedDiagonal", Flags)
bool FEFPBladeAxes::RunTest(const FString&)
{
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(FVector::ForwardVector, 40.f, Sweep, Normal);
	TestNearlyEqual(TEXT("sweeps across the slash"), FVector::DotProduct(Sweep, FVector::ForwardVector), 0.0, 1e-4);
	TestNearlyEqual(TEXT("plane holds the slash"), FVector::DotProduct(Normal, FVector::ForwardVector), 0.0, 1e-4);
	// Unreal: Y is screen right, Z is up.
	TestNearlyEqual(TEXT("upper left to lower right"), FMath::RadiansToDegrees(FMath::Atan2(Sweep.Z, Sweep.Y)), -40.0, 0.01);
	return true;
}

// ----- Stage table -----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPStageTable, "EFP.Rules.Stages.TenStagesWithSpecTargetCounts", Flags)
bool FEFPStageTable::RunTest(const FString&)
{
	// v5 (docs/스테이지배치.md, 2026-11-21; the bosses v2's): targets and MinMoves (the intended standard solution: one
	// move for all eight ordinary stages, two for the bosses). No star conditions since 2026-11-24. 1-5 is the Demon
	// Bull since 2026-11-25; since 11-26 two targets, its head and its weapon, a blow each.
	struct FWant { int32 Targets, MinMoves; };
	// (1-2 since 2026-11-26: two towers in a row, MinMoves 1 along the row, else one kick each)
	// (1-3, 1-4 since 2026-11-26: a stilt tower in front and one behind - three buildings - MinMoves 2: the main key, then
	// the two towers' floors in one line along z)
	// (2026-12-03, the user: region 2 gone, the run on to 1-10 - 1-6..1-10 two or three of the region's buildings each:
	// a move a building, 1-8's three towers one Good kick along their row, 1-10's two towers one kick along theirs)
	const FWant Wants[] = { { 4, 1 }, { 5, 1 }, { 6, 2 }, { 5, 2 }, { 2, 2 }, { 6, 2 }, { 7, 2 }, { 8, 1 }, { 7, 2 }, { 9, 2 } };
	if (!TestEqual(TEXT("stage count"), EFPStages::Num(), 10)) return false;
	for (int32 i = 0; i < 10; i++)
	{
		const FEFPStageDef& S = EFPStages::Get(i);
		TestEqual(*FString::Printf(TEXT("%s targets"), *S.Code), S.Targets.Num(), Wants[i].Targets);
		TestEqual(*FString::Printf(TEXT("%s min moves"), *S.Code), S.MinMoves, Wants[i].MinMoves);
		TestEqual(*FString::Printf(TEXT("%s region"), *S.Code), S.Region, 1);
		TestEqual(*FString::Printf(TEXT("%s code"), *S.Code), S.Code, FString::Printf(TEXT("1-%d"), i + 1));
		TestEqual(*FString::Printf(TEXT("%s boss"), *S.Code), S.bBoss, i == 4);
	}
	TestEqual(TEXT("1-4's new name"), EFPStages::Get(3).DisplayName, FString(TEXT("돌문 요새")));
	TestEqual(TEXT("1-10 ends the run"), EFPStages::Get(9).DisplayName, FString(TEXT("최후의 요새")));
	return true;
}

#endif
