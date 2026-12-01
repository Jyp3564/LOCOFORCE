// A villain that comes down with its structure dies of the fall (2026-11-19, the user's screenshots of 1-2: the
// floors came down as log decks under the grunts, the ride down was too gentle for an impact to kill them, and then
// they got back up and stood on the wreck and on cut stumps). Run: Automation RunTests EFP.Footing

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Destruction/EFPTarget.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKatanaComponent.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPBodySlicer.h"
#include "Core/ConvexSlicer.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags FootingFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** The lowest point of a target's capsule (cm). */
	double LowZ(const AEFPTarget* T)
	{
		const UPrimitiveComponent* C = T->GetBody();
		return C->Bounds.Origin.Z - C->Bounds.BoxExtent.Z;
	}

	/** Every standing villain (weak points aside) and where its feet started. */
	TMap<TWeakObjectPtr<AEFPTarget>, double> Villains(const AEFPStage* Stage)
	{
		TMap<TWeakObjectPtr<AEFPTarget>, double> Out;
		for (AEFPDamageableBody* B : Stage->GetBodies())
			if (AEFPTarget* T = Cast<AEFPTarget>(B); T && T->GetKind() != ETargetKind::WeakPoint) Out.Add(T, LowZ(T));
		return Out;
	}

	/** None alive ended up FallDeathDrop or more under where it stood. */
	void CheckNoneAliveBelow(FAutomationTestBase& Test, const TMap<TWeakObjectPtr<AEFPTarget>, double>& Start, const TCHAR* Case)
	{
		const double Drop = FEFPTuning::Get().FallDeathDrop * EFP::M;
		for (const TPair<TWeakObjectPtr<AEFPTarget>, double>& E : Start)
		{
			const AEFPTarget* T = E.Key.Get();
			if (!T || T->IsBroken()) continue;
			const double Down = E.Value - LowZ(T);
			Test.AddInfo(FString::Printf(TEXT("%s: %s alive, %.0f cm under where it stood (v %.1f m/s, sim %d)"), Case, *T->GetActorNameOrLabel(), Down,
				T->GetVelocityMS().Size(), T->GetBody()->IsSimulatingPhysics() ? 1 : 0));
			Test.TestTrue(*FString::Printf(TEXT("%s: %s is not left alive %.0f cm down"), Case, *T->GetActorNameOrLabel(), Down), Down < Drop);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPRideDown, "EFP.Footing.RidingTheSlabDownIsAFall", FootingFlags)
bool FEFPRideDown::RunTest(const FString&)
{
	// 1-1: all four posts go at once and the slab comes down flat with the three storeys on it (v5): all four die of
	// the fall, limp.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.6f);
	const TMap<TWeakObjectPtr<AEFPTarget>, double> Start = Villains(W.Stage);
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPBlock* K = Cast<AEFPBlock>(B); K && K->GetActorNameOrLabel().StartsWith(TEXT("Pillar"))) K->ApplyDamage(1.0e6f, FVector::ZeroVector);
	W.Step(5.f);
	int32 Dead = 0;
	for (const TPair<TWeakObjectPtr<AEFPTarget>, double>& E : Start)
		if (!E.Key.IsValid() || E.Key->IsBroken()) Dead++;
	// (2026-11-26: the fourth guard stands on the watchtower behind the hideout, which stays up)
	TestEqual(TEXT("the hideout's three dead"), Dead, 3);
	CheckNoneAliveBelow(*this, Start, TEXT("1-1 posts gone"));
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPLeftOnAPost, "EFP.Footing.LeftOnAPostTopWhenTheFloorGoesIsAFall", FootingFlags)
bool FEFPLeftOnAPost::RunTest(const FString&)
{
	// The user's second screenshot: a floor-1 grunt of 1-2 left standing on top of a lower post after floor 1 went,
	// only 0.4 m down. Both ways the floor can go from under it - pulled out sideways (it falls to the ground), or
	// broken - it dies of it, limp.
	for (int32 Way = 0; Way < 2; Way++)
	{
		FEFPTestWorld W;
		W.Stage->BuildStage(1);
		W.Step(0.3f);
		AEFPTarget* G = nullptr;
		AEFPDamageableBody* Floor1 = nullptr;
		AEFPDamageableBody* Post = nullptr;
		for (AEFPDamageableBody* B : W.Stage->GetBodies())
		{
			const FString N = B->GetActorNameOrLabel();
			if (N == TEXT("Target_W_Floor1")) G = Cast<AEFPTarget>(B);
			else if (N == TEXT("Floor1_W")) Floor1 = B;
			else if (N == TEXT("Leg_W_1")) Post = B;
		}
		if (!TestTrue(TEXT("1-2's floor-1 grunt, floor and post"), G && Floor1 && Post)) return false;
		// stand it over the post (on floor 1, which covers it)
		const FVector Over(Post->GetActorLocation().X, Post->GetActorLocation().Y, G->GetActorLocation().Z);
		G->SetActorLocation(Over, false, nullptr, ETeleportType::TeleportPhysics);
		W.Step(0.5f);
		TestFalse(TEXT("standing on floor 1, fine"), G->IsBroken());
		TWeakObjectPtr<AEFPTarget> Weak(G);
		if (Way == 0)
		{
			// pulled out sideways, clear of the tower: it falls to the ground
			Floor1->GetBody()->SetWorldLocation(Floor1->GetActorLocation() + FVector(0, 700.0, 0), false, nullptr, ETeleportType::TeleportPhysics);
			Floor1->GetBody()->WakeRigidBody();
		}
		else
		{
			Floor1->ApplyDamage(1.0e6f, FVector::ZeroVector);
		}
		G->GetBody()->WakeRigidBody();
		const bool bDied = W.StepUntil(3.f, [&] { return !Weak.IsValid() || Weak->IsBroken(); });
		const TCHAR* How = Way == 0 ? TEXT("floor pulled out") : TEXT("floor broken");
		TestTrue(*FString::Printf(TEXT("%s: not left standing on the post"), How), bDied);
		if (bDied && Weak.IsValid()) TestEqual(*FString::Printf(TEXT("%s: limp"), How), (int32)Weak->GetDeath(), (int32)EEFPDeath::Limp);
		W.Stage->ClearStage();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPNoStandingOnWreck, "EFP.Footing.NobodyStandsOnTheWreckBelowWhereItStood", FootingFlags)
bool FEFPNoStandingOnWreck::RunTest(const FString&)
{
	// 1-1 and 1-2 with every block cut once on a slant (the dev -EFPCutAt cut), and 1-2 with only its towers' stilts
	// cut at a few heights: whatever comes down, nobody is left alive on the wreck a fall's height below where it stood.
	struct FCase { int32 Stage; const TCHAR* Only; float Height; const TCHAR* Name; };
	const FCase Cases[] = {
		{ 0, nullptr, 0.f, TEXT("1-1 all cut") },
		{ 1, nullptr, 0.f, TEXT("1-2 all cut") },
		{ 1, TEXT("Leg"), 0.6f, TEXT("1-2 stilts at 0.6 m") },
		{ 1, TEXT("Leg"), 1.6f, TEXT("1-2 stilts at 1.6 m") },
		{ 1, TEXT("Leg"), 2.6f, TEXT("1-2 stilts at 2.6 m") },
	};
	for (const FCase& C : Cases)
	{
		FEFPTestWorld W;
		W.Stage->BuildStage(C.Stage);
		W.Step(0.6f);
		const TMap<TWeakObjectPtr<AEFPTarget>, double> Start = Villains(W.Stage);
		const double Ground = W.Stage->GetActorLocation().Z;
		int32 Cut = 0;
		for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		{
			if (!EFPBodySlicer::CanSlice(B) || (C.Only && !B->GetActorNameOrLabel().StartsWith(C.Only))) continue;
			FVector At = B->GetActorLocation();
			if (C.Only) At.Z = Ground + C.Height * EFP::M;
			TArray<AEFPBlockPiece*> Parts;
			EFPBodySlicer::Slice(B, FEFPPlane(FVector(0.35, 0.25, 1.0).GetSafeNormal(), At), 3.f, 0.3f, Parts);
			Cut++;
		}
		AddInfo(FString::Printf(TEXT("%s: %d cut"), C.Name, Cut));
		W.Step(8.f);
		CheckNoneAliveBelow(*this, Start, C.Name);
		W.Stage->ClearStage();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPNoStandingAfterSlash, "EFP.Footing.NobodyStandsOnTheWreckAfterAKatanaSlash", FootingFlags)
bool FEFPNoStandingAfterSlash::RunTest(const FString&)
{
	// 1-2 slashed with the katana from the front (perfect: the biggest budget) across the tower at several places and
	// heights, as the user played it.
	for (float X : { -5.f, -3.5f, -2.f }) // across the west tower (two towers since 2026-11-26, centres x ±3.5)
		for (float Y : { 1.0f, 2.0f, 2.8f, 4.5f })
		{
			FEFPTestWorld W;
			W.Stage->BuildStage(1);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AEFPPlayer* Trooper = W.World->SpawnActor<AEFPPlayer>(W.Stage->SpecToWorld(FVector(0, 2.2f, -60.f)), FRotator::ZeroRotator, P);
			Trooper->bDriveCamera = false;
			W.Step(0.6f);
			const TMap<TWeakObjectPtr<AEFPTarget>, double> Start = Villains(W.Stage);
			Trooper->DebugSlashFrom(W.Stage->SpecToWorld(FVector(X, Y, -12.f)), W.Stage->GetActorQuat().RotateVector(FVector(1, 0, 0)), EGaugeGrade::Perfect);
			W.Step(9.f);
			CheckNoneAliveBelow(*this, Start, *FString::Printf(TEXT("1-2 slash x %.1f y %.1f (cut %d)"), X, Y, Trooper->GetKatana()->GetBodiesCut()));
			W.Stage->ClearStage();
		}
	return true;
}

#endif
