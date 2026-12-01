// The katana (spec: 카타나, 검증 기준). Run: Automation RunTests EFP.Katana

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKatanaComponent.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPBodySlicer.h"
#include "Destruction/EFPLookMesh.h"
#include "ProceduralMeshComponent.h"
#include "Core/ConvexSlicer.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Core/EFPTimeSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags KatanaFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr int32 Barracks = 5; // 2-1 경사 막사

	/** Stage 2-1 standing, with a trooper to fly in. */
	struct FEFPKatanaWorld : FEFPTestWorld
	{
		AEFPPlayer* Trooper = nullptr;

		FEFPKatanaWorld()
		{
			Stage->BuildStage(Barracks);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Trooper = World->SpawnActor<AEFPPlayer>(Stage->SpecToWorld(FVector(0, 2.2f, -60.f)), FRotator::ZeroRotator, P);
			Trooper->bDriveCamera = false;
			Step(0.6f);
		}

		/** Toward the structure (Unity +Z). */
		FVector In() const { return Stage->GetActorQuat().RotateVector(FVector(1, 0, 0)); }

		double VolumeM3(const AEFPBlock* B) const
		{
			return EFPConvexSlicer::Volume(B->WorldHull()) / (EFP::M * EFP::M * EFP::M);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaCut, "EFP.Katana.InReachCutsDiagonallyAndTheUpperPartSlides", KatanaFlags)
bool FEFPKatanaCut::RunTest(const FString&)
{
	FEFPKatanaWorld W;
	// Every block standing before, with its volume
	TMap<TWeakObjectPtr<AEFPBlock>, double> Before;
	for (AEFPDamageableBody* B : W.Stage->GetBodies())
		if (AEFPBlock* K = Cast<AEFPBlock>(B)) Before.Add(K, W.VolumeM3(K));

	// 12 m in front of the right front post, level with its top half: inside the blade's 14 m
	W.Trooper->DebugSlashFrom(W.Stage->SpecToWorld(FVector(1.f, 2.2f, -12.f)), W.In(), EGaugeGrade::Normal);
	const UEFPKatanaComponent* K = W.Trooper->GetKatana();
	TestFalse(TEXT("in reach: not a whiff"), K->Whiffed());
	TestTrue(TEXT("something cut"), K->GetBodiesCut() >= 1);
	const TArray<TObjectPtr<AEFPBlockPiece>> Pieces = K->GetLastPieces();
	TestEqual(TEXT("two parts per cut"), Pieces.Num(), K->GetBodiesCut() * 2);

	// The parts add up to what was cut, each part has its cut face last and it lies on the cut plane
	double CutVolume = 0.0;
	for (const TPair<TWeakObjectPtr<AEFPBlock>, double>& E : Before)
		if (!E.Key.IsValid()) CutVolume += E.Value;
	double PartsVolume = 0.0;
	for (const AEFPBlockPiece* P : Pieces) PartsVolume += P->GetVolumeM3();
	AddInfo(FString::Printf(TEXT("cut %d bodies, %.3f m3 -> parts %.3f m3"), K->GetBodiesCut(), CutVolume, PartsVolume));
	TestNearlyEqual(TEXT("the parts add up to what was cut"), (float)PartsVolume, (float)CutVolume, 0.01f);
	TestTrue(TEXT("cut bodies left the world"), CutVolume > 0.1);

	// The upper part of each cut slides down its slanted face
	struct FUpper { TWeakObjectPtr<AEFPBlockPiece> Piece; FVector Start; };
	TArray<FUpper> Uppers;
	for (int32 i = 0; i + 1 < Pieces.Num(); i += 2)
	{
		AEFPBlockPiece* A = Pieces[i];
		AEFPBlockPiece* B = Pieces[i + 1];
		AEFPBlockPiece* Up = A->GetActorLocation().Z > B->GetActorLocation().Z ? A : B;
		Uppers.Add({ Up, Up->GetActorLocation() });
	}
	W.Step(1.2f);
	bool bSlid = false;
	for (const FUpper& U : Uppers)
	{
		if (!U.Piece.IsValid()) continue;
		const FVector Now = U.Piece->GetActorLocation();
		AddInfo(FString::Printf(TEXT("upper part moved %.0f cm, %.0f cm down"), (Now - U.Start).Size(), U.Start.Z - Now.Z));
		bSlid |= (Now - U.Start).Size() > 20.0 && Now.Z < U.Start.Z;
	}
	TestTrue(TEXT("an upper part slides down its cut"), bSlid);
	return true;
}

// The cut's shake (2026-11-25, the user: one concise shake with the stroke): a cut that meets something gives one
// push of the view and no trauma shake; a whiff gives none.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaSnap, "EFP.Katana.ACutGivesOnePushAlongTheStroke", KatanaFlags)
bool FEFPKatanaSnap::RunTest(const FString&)
{
	FEFPKatanaWorld W;
	UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(W.World);
	if (!TestNotNull(TEXT("time"), Time)) return false;
	int32 Shakes = 0;
	Time->OnShake.AddLambda([&](float, float) { Shakes++; });
	const int32 Snaps0 = Time->SnapCount;
	W.Trooper->DebugSlashFrom(W.Stage->SpecToWorld(FVector(1.f, 2.2f, -30.f)), W.In(), EGaugeGrade::Perfect);
	TestEqual(TEXT("a whiff: no push"), Time->SnapCount - Snaps0, 0);
	W.Trooper->DebugSlashFrom(W.Stage->SpecToWorld(FVector(1.f, 2.2f, -12.f)), W.In(), EGaugeGrade::Perfect);
	TestFalse(TEXT("in reach"), W.Trooper->GetKatana()->Whiffed());
	TestEqual(TEXT("one push"), Time->SnapCount - Snaps0, 1);
	TestEqual(TEXT("no trauma shake"), Shakes, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaWhiff, "EFP.Katana.OutOfReachCutsNothing", KatanaFlags)
bool FEFPKatanaWhiff::RunTest(const FString&)
{
	FEFPKatanaWorld W;
	const int32 Bodies = W.Stage->GetBodies().Num();
	W.Trooper->DebugSlashFrom(W.Stage->SpecToWorld(FVector(1.f, 2.2f, -30.f)), W.In(), EGaugeGrade::Perfect);
	TestTrue(TEXT("out of reach: a whiff"), W.Trooper->GetKatana()->Whiffed());
	TestEqual(TEXT("nothing cut"), W.Trooper->GetKatana()->GetBodiesCut(), 0);
	TestEqual(TEXT("no new parts"), W.Stage->GetBodies().Num(), Bodies);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaCharge, "EFP.Katana.ChargesFromAfarAndTheClickCutsTheBarracksDown", KatanaFlags)
bool FEFPKatanaCharge::RunTest(const FString&)
{
	FEFPKatanaWorld W;
	// (along the right front post's inner side, where a cut catches on it and its slant takes all three)
	W.Trooper->DebugChargeFrom(W.Stage->SpecToWorld(FVector(0.5f, 2.2f, -40.f)), W.In(), EGaugeGrade::Normal);
	TestEqual(TEXT("the click starts a charge, not a cut"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Charging);
	// The cut line comes up once the barracks is in reach; then the player clicks
	if (!TestTrue(TEXT("in reach during the charge"), W.StepUntil(3.f, [&] { return W.Trooper->IsKatanaInReach(); }))) return false;
	TestEqual(TEXT("no cut of its own"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Charging);
	W.Trooper->DebugCutNow();
	// (2026-11-26: two stilt towers stand in front of and behind the barracks, a guard on each - a second move)
	W.StepUntil(8.f, [&] { return W.Stage->RemainingTargets() <= 2; });
	AddInfo(FString::Printf(TEXT("charged %.1f m, cut %d, targets left %d"), W.Trooper->GetKatana()->GetChargeDistanceM(),
		W.Trooper->GetKatana()->GetBodiesCut(), W.Stage->RemainingTargets()));
	TestTrue(TEXT("the charge carries the blade 20 m and more toward the barracks (clicked as soon as in reach)"), W.Trooper->GetKatana()->GetChargeDistanceM() > 20.f);
	TestEqual(TEXT("one slash brings the roof down on all four, the towers' two guards left"), W.Stage->RemainingTargets(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaCutNow, "EFP.Katana.SecondClickCutsWhereItIs", KatanaFlags)
bool FEFPKatanaCutNow::RunTest(const FString&)
{
	FEFPKatanaWorld W;
	W.Trooper->DebugChargeFrom(W.Stage->SpecToWorld(FVector(0, 2.2f, -60.f)), W.In(), EGaugeGrade::Normal);
	W.Frame();
	W.Frame();
	W.Trooper->DebugCutNow();
	W.Frame();
	W.Frame();
	TestNotEqual(TEXT("the second click ends the charge with a cut"), (int32)W.Trooper->GetState(), (int32)EEFPPlayerState::Charging);
	TestTrue(TEXT("cut in mid-air, far short of the barracks"), W.Trooper->GetKatana()->Whiffed());
	TestTrue(TEXT("within 10 m"), W.Trooper->GetKatana()->GetChargeDistanceM() < 10.f);
	TestEqual(TEXT("all six still there"), W.Stage->RemainingTargets(), 6); // (v5 2-1: two on each roof; the towers' two, 11-26)
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaNoAutoCut, "EFP.Katana.ChargeNeverCutsByItself", KatanaFlags)
bool FEFPKatanaNoAutoCut::RunTest(const FString&)
{
	// Straight down at the bare ground beside the structure, no click: it never slashes - it stops against the
	// ground and the attempt ends there (it used to cut 2.7 m above the floor by itself).
	FEFPKatanaWorld W;
	bool bSlashed = false;
	W.Trooper->DebugChargeFrom(W.Stage->GetActorLocation() + FVector(-600.0, 1000.0, 2000.0), FVector(0.2, 0, -1), EGaugeGrade::Normal);
	W.StepUntil(3.5f, [&]
	{
		bSlashed |= W.Trooper->GetState() == EEFPPlayerState::Slashing;
		return W.Trooper->GetState() == EEFPPlayerState::Done;
	});
	TestFalse(TEXT("never slashed"), bSlashed);
	TestEqual(TEXT("nothing cut"), W.Trooper->GetKatana()->GetBodiesCut(), 0);
	TestEqual(TEXT("ended against the ground"), (int32)W.Trooper->GetLastEnd(), (int32)EEFPAttemptEnd::Collided);
	TestTrue(TEXT("down at the ground"), W.Trooper->GetFeet().Z - W.Stage->GetActorLocation().Z < 150.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaCutsOnContact, "EFP.Katana.RunningIntoSomethingCuttableCutsIt", KatanaFlags)
bool FEFPKatanaCutsOnContact::RunTest(const FString&)
{
	// No click: the charge runs into the barracks and cuts there (it used to just stop dead against it)
	FEFPKatanaWorld W;
	bool bSlashed = false;
	W.Trooper->DebugChargeFrom(W.Stage->SpecToWorld(FVector(0, 2.2f, -40.f)), W.In(), EGaugeGrade::Normal);
	W.StepUntil(6.f, [&]
	{
		bSlashed |= W.Trooper->GetState() == EEFPPlayerState::Slashing;
		return W.Trooper->GetState() == EEFPPlayerState::Done;
	});
	TestTrue(TEXT("cut on contact"), bSlashed);
	TestTrue(TEXT("something cut"), W.Trooper->GetKatana()->GetBodiesCut() > 0);
	TestNotEqual(TEXT("not a crash"), (int32)W.Trooper->GetLastEnd(), (int32)EEFPAttemptEnd::Collided);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaNoTimeLimit, "EFP.Katana.ChargeGoesOnUntilItMeetsSomething", KatanaFlags)
bool FEFPKatanaNoTimeLimit::RunTest(const FString&)
{
	// Started early in the glide, about 200 m out (it used to run out after 3 s / 165 m, short of the structure)
	FEFPKatanaWorld W;
	bool bSlashed = false;
	W.Trooper->DebugChargeFrom(W.Stage->SpecToWorld(FVector(0, 2.2f, -200.f)), W.In(), EGaugeGrade::Normal);
	W.StepUntil(8.f, [&]
	{
		bSlashed |= W.Trooper->GetState() == EEFPPlayerState::Slashing;
		return W.Trooper->GetState() == EEFPPlayerState::Done;
	});
	AddInfo(FString::Printf(TEXT("charged %.1f m"), W.Trooper->GetKatana()->GetChargeDistanceM()));
	TestTrue(TEXT("charged all the way (over 190 m)"), W.Trooper->GetKatana()->GetChargeDistanceM() > 190.f);
	TestTrue(TEXT("and cut what it met"), bSlashed);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKatanaRealMesh, "EFP.Katana.IslandWoodAndStoneSplitTheirRealMesh", KatanaFlags)
bool FEFPKatanaRealMesh::RunTest(const FString&)
{
	// On the island (1-1) a cut splits the real log bundle and the real rock (the user, 11-18): each part shows its
	// side of the mesh, closed with a cut face, inside its own convex part; cutting a part again still does.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.1f);
	auto Find = [&](const TCHAR* Name) -> AEFPBlock*
	{
		for (AEFPDamageableBody* B : W.Stage->GetBodies())
			if (AEFPBlock* K = Cast<AEFPBlock>(B))
				if (K->GetActorNameOrLabel() == Name) return K;
		return nullptr;
	};
	auto CheckParts = [&](const FString& What, const TArray<AEFPBlockPiece*>& Parts)
	{
		if (!TestEqual(*(What + TEXT(": two parts")), Parts.Num(), 2)) return;
		for (const AEFPBlockPiece* P : Parts)
		{
			UProceduralMeshComponent* Look = P->GetLookMesh();
			if (!TestNotNull(*(What + TEXT(": the part shows the real mesh")), Look)) continue;
			int32 Tris = 0, CapTris = 0;
			TArray<FEFPLookSection> Sections;
			P->GatherWorldLook(Sections);
			for (const FEFPLookSection& S : Sections)
			{
				Tris += S.Triangles.Num() / 3;
				if (S.bCap) CapTris += S.Triangles.Num() / 3;
			}
			TestTrue(*FString::Printf(TEXT("%s: mesh left (%d triangles)"), *What, Tris), Tris > 50);
			TestTrue(*FString::Printf(TEXT("%s: the cut face is closed (%d triangles)"), *What, CapTris), CapTris > 0);
			TestFalse(*(What + TEXT(": the look never collides")), Look->IsCollisionEnabled());
			// inside the part's own convex hull, give or take the kit's few centimetres
			FBox Hull(ForceInit);
			for (const FEFPPolygon& F : P->WorldHull())
				for (const FVector& V : F) Hull += V;
			TestTrue(*(What + TEXT(": the look lies within the part")), Hull.ExpandBy(5.0).IsInside(Look->Bounds.GetBox()));
		}
	};

	AEFPBlock* Post = Find(TEXT("Pillar_Wood_1"));
	if (!TestNotNull(TEXT("a post"), Post)) return false;
	{
		TArray<FEFPLookSection> Look;
		TestTrue(TEXT("the log bundle can be cut for real"), Post->GatherWorldLook(Look));
	}
	const FVector C = Post->GetActorLocation();
	TArray<AEFPBlockPiece*> Parts;
	TestTrue(TEXT("post cut"), EFPBodySlicer::Slice(Post, FEFPPlane(FVector(0.3, 0.2, 1).GetSafeNormal(), C), 1.2f, 0.f, Parts));
	CheckParts(TEXT("post"), Parts);
	if (Parts.Num() == 2)
	{
		AEFPBlockPiece* Upper = Parts[0]->GetActorLocation().Z > Parts[1]->GetActorLocation().Z ? Parts[0] : Parts[1];
		TArray<AEFPBlockPiece*> Again;
		TestTrue(TEXT("the part cut again"), EFPBodySlicer::Slice(Upper, FEFPPlane(FVector(1, 0, 0.2).GetSafeNormal(), Upper->GetActorLocation()), 1.2f, 0.f, Again));
		CheckParts(TEXT("part"), Again);
	}

	// (stone: 1-3's bridge - 1-1 is all wood since 11-27)
	W.Stage->BuildStage(2);
	W.Step(0.6f);
	AEFPBlock* Slab = Find(TEXT("Bridge_Stone"));
	if (!TestNotNull(TEXT("a stone block"), Slab)) return false;
	TArray<AEFPBlockPiece*> Rock;
	TestTrue(TEXT("rock cut"), EFPBodySlicer::Slice(Slab, FEFPPlane(FVector(0.2, 1, 0.3).GetSafeNormal(), Slab->GetActorLocation()), 1.2f, 0.f, Rock));
	CheckParts(TEXT("rock"), Rock);
	W.Step(0.2f);
	W.Stage->ClearStage();
	return true;
}

#endif
