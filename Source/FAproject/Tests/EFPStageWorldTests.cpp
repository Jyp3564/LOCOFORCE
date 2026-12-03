// Stage play checks in a real (headless) game world, stepped at the Unity build's fixed 0.02 s.
// Run: Automation RunTests EFP.World

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Stage/EFPStageData.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPLookMesh.h"
#include "Core/EFPTuning.h"
#include "Core/EFPCollision.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags WorldFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPStagesSettleUndamaged, "EFP.World.StagesStandStillUndamagedFor5s", WorldFlags)
bool FEFPStagesSettleUndamaged::RunTest(const FString&)
{
	// v2 principle 2: nothing moves for 5 s after the load (the movers aside), nothing is damaged, nobody dies.
	const int32 Expected[] = { 4, 5, 6, 5, 2, 6, 7, 8, 7, 9 }; // (1-6..1-10 of the region's buildings, 2026-12-03) // (1-3..2-4: + towers in front and behind, 11-26) // v5 (2026-11-21); 1-5 the Demon Bull's head (2026-11-25) and weapon (11-26); 1-2 two towers 3 + 2 (11-26)
	FEFPTestWorld W;
	for (int32 i = 0; i < EFPStages::Num(); i++)
	{
		W.Stage->BuildStage(i);
		const FString Code = EFPStages::Get(i).Code;
		TestEqual(*FString::Printf(TEXT("%s targets at load"), *Code), W.Stage->RemainingTargets(), Expected[i]);
		W.Step(5.f);
		TestEqual(*FString::Printf(TEXT("%s targets after 5 s"), *Code), W.Stage->RemainingTargets(), Expected[i]);
		TestFalse(*FString::Printf(TEXT("%s no damage after 5 s"), *Code), W.Stage->AnyDamageTaken());
		TestTrue(*FString::Printf(TEXT("%s everything still after 5 s"), *Code), W.Stage->AllBodiesSlow(FEFPTuning::Get().SettleSpeed));
	}
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPPhysicsRuns, "EFP.World.PhysicsRunsAndBodiesAreInitialised", WorldFlags)
bool FEFPPhysicsRuns::RunTest(const FString&)
{
	// Guards the other world tests: actors got BeginPlay (durability set) and the stepped world really simulates.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	AEFPTarget* Lifted = W.AddTarget(ETargetKind::Grunt, FVector(7.5f, 0, 0), TEXT("Target_C")); // alone on the ground
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
	{
		TestTrue(*FString::Printf(TEXT("%s began play"), *B->GetName()), B->HasActorBegunPlay());
		if (AEFPBlock* K = Cast<AEFPBlock>(B))
			TestEqual(*FString::Printf(TEXT("%s durability"), *K->GetName()), K->GetDurability(),
				FEFPMaterialSpec::Get(K->GetMaterialKind()).Durability);
	}
	if (!TestNotNull(TEXT("target C"), Lifted)) return false;
	const double StartZ = Lifted->GetActorLocation().Z + 300.0;
	Lifted->SetActorLocation(Lifted->GetActorLocation() + FVector(0, 0, 300.0), false, nullptr, ETeleportType::TeleportPhysics);
	Lifted->GetBody()->WakeRigidBody();
	// 0.3 s of free fall is 44 cm, well before it lands.
	W.Step(0.3f);
	TestTrue(TEXT("lifted target is falling"), Lifted->GetActorLocation().Z < StartZ - 30.0);
	// A grunt dropped 3 m dies of the landing (≈230 N·s against its 40 N·s threshold), as the spec's fall kill says.
	TWeakObjectPtr<AEFPTarget> Weak(Lifted);
	W.Step(1.0f);
	TestTrue(TEXT("killed by the fall"), !Weak.IsValid() || Weak->IsBroken());
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPKickPowerThroughPosts, "EFP.World.KickThroughTwoWoodPostsSpends80", WorldFlags)
bool FEFPKickPowerThroughPosts::RunTest(const FString&)
{
	// 1-1: kick power resolved directly on the two left posts (the kick's sweep comes with the player port).
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.6f);
	float Power = 100.f;
	int32 Broken = 0;
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
	{
		AEFPBlock* K = Cast<AEFPBlock>(B);
		// (the hideout's own: the watchtower behind it, 2026-11-26, has legs on that side too)
		if (!K || !K->GetActorNameOrLabel().StartsWith(TEXT("Pillar")) || K->GetActorLocation().Y > -100.0) continue;
		Power = K->ReceiveKick(Power, FVector::ForwardVector);
		Broken++;
	}
	TestEqual(TEXT("left posts"), Broken, 2);
	TestNearlyEqual(TEXT("power spent"), 100.f - Power, 80.f, 1e-3f);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPExplosiveKillsGround, "EFP.World.ExplosiveKillsTargetOnGround", WorldFlags)
bool FEFPExplosiveKillsGround::RunTest(const FString&)
{
	// A drum at (6, 0.5, 0) by 1-1, 1.5 m from a grunt alone at (7.5, 0, 0) (the test's own: v5 has no drum there).
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.AddDrum(FVector(6, 0.5f, 0));
	W.AddTarget(ETargetKind::Grunt, FVector(7.5f, 0, 0), TEXT("Target_C"));
	W.Step(0.6f);
	int32 Kills = 0, Booms = 0;
	W.Stage->OnTargetKilled.AddLambda([&](AEFPTarget*) { Kills++; });
	W.Stage->OnExplosion.AddLambda([&](AEFPExplosive*) { Booms++; });
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPExplosive* E = Cast<AEFPExplosive>(B)) E->ReceiveKick(100.f, FVector::ForwardVector);
	W.Step(0.5f);
	TestEqual(TEXT("explosions"), Booms, 1);
	TestTrue(TEXT("target C died"), Kills >= 1);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPVillainRagdoll, "EFP.World.BeatenVillainFliesOffAsRagdoll", WorldFlags)
bool FEFPVillainRagdoll::RunTest(const FString&)
{
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.3f);
	AEFPTarget* Grunt = nullptr;
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPTarget* T = Cast<AEFPTarget>(B))
			if (T->GetKind() == ETargetKind::Grunt && T->GetVillain()->GetSkeletalMeshAsset()) { Grunt = T; break; }
	if (!TestNotNull(TEXT("a grunt with its villain"), Grunt)) return false;
	TestNotNull(TEXT("the villain has a physics asset"), Grunt->GetVillain()->GetPhysicsAsset());
	USkeletalMeshComponent* V = Grunt->GetVillain();
	const FVector Start = V->GetComponentLocation();
	Grunt->ReceiveKick(1000.f, FVector::ForwardVector);
	TestTrue(TEXT("beaten"), Grunt->IsBroken());
	TestTrue(TEXT("ragdoll"), Grunt->IsRagdoll());
	TestTrue(TEXT("simulating"), V->IsSimulatingPhysics());
	TestNull(TEXT("off its capsule"), V->GetAttachParent());
	W.Step(0.3f);
	const FVector Now = V->GetComponentLocation();
	TestTrue(FString::Printf(TEXT("thrown along the hit (%.0f cm)"), Now.X - Start.X), Now.X - Start.X > 2.0 * EFP::M);
	TestTrue(TEXT("still there for a moment"), IsValid(Grunt));
	W.Stage->ClearStage();
	return true;
}

namespace
{
	/** A grunt alone on the sand by 1-1 (the test's own; v5 stands all 1-1's on the structure). */
	AEFPTarget* TargetC(FEFPTestWorld& W)
	{
		return W.AddTarget(ETargetKind::Grunt, FVector(7.5f, 0, 0), TEXT("Target_C"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPFallDeathLimp, "EFP.World.FallenVillainSlumpsWhereItIsThenVanishes", WorldFlags)
bool FEFPFallDeathLimp::RunTest(const FString&)
{
	// The user, 11-19: beaten by a fall, a villain is not thrown off (every one used to fly +X); it slumps where it
	// lands as a ragdoll, then pours away (vertex collapse).
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.3f);
	AEFPTarget* C = TargetC(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	C->SetActorLocation(C->GetActorLocation() + FVector(0, 0, 400.0), false, nullptr, ETeleportType::TeleportPhysics);
	C->GetBody()->WakeRigidBody();
	TWeakObjectPtr<AEFPTarget> Weak(C);
	if (!TestTrue(TEXT("killed by the fall"), W.StepUntil(2.f, [&] { return !Weak.IsValid() || Weak->IsBroken(); }))) return false;
	if (!TestTrue(TEXT("still there for a moment"), Weak.IsValid())) return false;
	TestTrue(TEXT("a ragdoll"), C->IsRagdoll());
	TestTrue(TEXT("gone limp, not thrown"), C->DiedLimp());
	const FVector At = C->GetVillain()->Bounds.Origin;
	W.Step(0.6f);
	const double Slid = FVector::Dist2D(C->GetVillain()->Bounds.Origin, At);
	TestTrue(FString::Printf(TEXT("slumps where it fell (%.0f cm)"), Slid), Slid < 120.0);
	TestTrue(TEXT("vanishes after its ragdoll time"), W.StepUntil(FEFPTuning::Get().RagdollLifetime + 0.5f, [&] { return !Weak.IsValid() || Weak->IsVanishing(); }));
	W.Step(FEFPTuning::Get().CollapseTime + 0.2f);
	TestFalse(TEXT("gone"), Weak.IsValid());
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPStumble, "EFP.World.JoltedVillainStumblesAndStandsBackUp", WorldFlags)
bool FEFPStumble::RunTest(const FString&)
{
	// The user, 11-19: one jolted but not beaten looks about to fall and rights itself.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.6f);
	AEFPTarget* C = TargetC(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	C->GetBody()->WakeRigidBody();
	C->GetBody()->AddImpulse(FVector(0, 1, 0) * (FEFPTuning::Get().TargetMass * 3.5f * EFP::M)); // 3.5 m/s sideways
	float Peak = 0.f;
	for (float S = 0.f; S < 0.6f; S += 0.02f) { W.Frame(); Peak = FMath::Max(Peak, C->GetStaggerDeg()); }
	TestTrue(FString::Printf(TEXT("it stumbles (%.0f°)"), Peak), Peak > 12.f);
	// (if it went right over, it gets up once it and all round it have been still for RightAfter)
	W.Step(5.f);
	TestFalse(TEXT("not beaten"), C->IsBroken());
	TestTrue(FString::Printf(TEXT("its body straight again (%.1f°)"), C->GetStaggerDeg()), C->GetStaggerDeg() < 1.f);
	TestTrue(TEXT("standing upright"), (C->GetBody()->GetUpVector() | FVector::UpVector) > 0.98);
	TestTrue(TEXT("the body stands with its capsule"), (C->GetVillain()->GetUpVector() | FVector::UpVector) > 0.98);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPGetsBackUp, "EFP.World.TippedOverVillainGetsBackUp", WorldFlags)
bool FEFPGetsBackUp::RunTest(const FString&)
{
	// The user, 11-19: one knocked over but not beaten doesn't lie there looking beaten - it gets back up where it lies.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.6f);
	AEFPTarget* C = TargetC(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	// Laid on its side on the sand (its centre at its radius over the ground), at rest.
	const FVector Feet = C->GetActorLocation() - FVector(0, 0, C->GetSimpleCollisionHalfHeight());
	C->SetActorLocationAndRotation(Feet + FVector(0, 0, C->GetSimpleCollisionRadius() + 2.0), FRotator(90.f, 0.f, 0.f), false, nullptr,
		ETeleportType::TeleportPhysics);
	C->GetBody()->WakeRigidBody();
	TestTrue(TEXT("it starts getting up"), W.StepUntil(2.f, [&] { return C->IsRighting(); }));
	W.Step(1.5f);
	TestFalse(TEXT("not beaten"), C->IsBroken());
	TestFalse(TEXT("done getting up"), C->IsRighting());
	TestTrue(TEXT("standing upright"), (C->GetBody()->GetUpVector() | FVector::UpVector) > 0.98);
	const double Bottom = C->GetActorLocation().Z - C->GetSimpleCollisionHalfHeight();
	TestTrue(FString::Printf(TEXT("on its feet on the ground (%.0f cm off)"), Bottom - Feet.Z), FMath::Abs(Bottom - Feet.Z) < 20.0);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTargetFallsWhenFloorGoes, "EFP.World.TargetFallsWhenItsFloorBreaks", WorldFlags)
bool FEFPTargetFallsWhenFloorGoes::RunTest(const FString&)
{
	// 1-1: one grunt stands on a block. Break the block: the grunt must not stay standing on nothing.
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	W.Step(0.3f);
	AEFPTarget* OnBlock = nullptr;
	AEFPBlock* Floor = nullptr;
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
	{
		AEFPTarget* T = Cast<AEFPTarget>(B);
		if (!T || T->GetKind() == ETargetKind::WeakPoint) continue;
		FCollisionQueryParams Q; Q.AddIgnoredActor(T);
		FHitResult H;
		const FVector Bottom = T->GetActorLocation() - FVector(0, 0, 80.0 * AEFPTarget::SizeMultiplier(T->GetKind()));
		if (W.World->LineTraceSingleByObjectType(H, Bottom + FVector(0, 0, 5), Bottom - FVector(0, 0, 50), EFPCollision::Solid(), Q))
			if (AEFPBlock* Bl = Cast<AEFPBlock>(H.GetActor())) { OnBlock = T; Floor = Bl; break; }
	}
	if (!TestNotNull(TEXT("a grunt on a block"), OnBlock)) return false;
	const double Z0 = OnBlock->GetActorLocation().Z;
	Floor->ApplyDamage(1.0e6f, FVector::DownVector);
	TestTrue(TEXT("the block broke"), Floor->IsBroken());
	W.Step(1.5f);
	TestTrue(FString::Printf(TEXT("the grunt came down (%.0f cm) or went"), IsValid(OnBlock) ? Z0 - OnBlock->GetActorLocation().Z : -1.0),
		!IsValid(OnBlock) || OnBlock->IsBroken() || Z0 - OnBlock->GetActorLocation().Z > 30.0);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPBlocksWearTheKits, "EFP.World.StructureBlocksWearTheHarbourKits", WorldFlags)
bool FEFPBlocksWearTheKits::RunTest(const FString&)
{
	// Every block of every stage shows kit pieces fitted over its own (hidden, still colliding) box
	for (int32 Stage = 0; Stage < EFPStages::Num(); Stage++)
	{
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		int32 Blocks = 0, Dressed = 0;
		for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		{
			AEFPBlock* Bl = Cast<AEFPBlock>(B);
			if (!Bl || Bl->IsGuard()) continue; // (a boss's club wears nothing: the boss's own flail is its look)
			Blocks++;
			if (Bl->GetLooks().Num() == 0) continue;
			Dressed++;
			// fitted, side by side: the pieces' rendered bounds, together, are the block's box along each of its own
			// axes (a piece turned 90° in the block's non-uniform scale once drew with its sides swapped). By the box
			// each piece's vertices fill (2026-11-26): the island's plank deck stores bounds 40% longer than its planks,
			// and fitted by those it drew short of its posts.
			const FTransform Unscaled(Bl->GetActorQuat(), Bl->GetActorLocation());
			FBox Got(ForceInit);
			for (const UStaticMeshComponent* L : Bl->GetLooks())
				if (L && L->GetStaticMesh())
					Got += EFPLookMesh::GeometryBox(L->GetStaticMesh()).TransformBy(L->GetComponentTransform()).TransformBy(Unscaled.Inverse());
			// (what reaches beyond the box - knee braces, a ladder - is dress: never part of the look a cut splits)
			for (const UStaticMeshComponent* D : Bl->GetDress())
				TestFalse(TEXT("dress never collides"), D->IsCollisionEnabled());
			const FVector Want = EFP::SizeToScale(Bl->GetSizeM()).GetAbs() * 100.0;
			TestTrue(FString::Printf(TEXT("%s %s fits its box (want %s, got %s)"), *EFPStages::Get(Stage).Code, *Bl->GetName(),
				*Want.ToCompactString(), *Got.GetSize().ToCompactString()), Got.GetSize().Equals(Want, 2.0) && Got.GetCenter().Size() < 2.0);
			TestTrue(TEXT("still collides"), Bl->GetBody() && Bl->GetBody()->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
			for (const UStaticMeshComponent* L : Bl->GetLooks())
				TestFalse(TEXT("dressing never collides"), L->IsCollisionEnabled());
		}
		TestEqual(*(EFPStages::Get(Stage).Code + TEXT(" every block dressed")), Dressed, Blocks);
		W.Stage->ClearStage();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPStageAims, "EFP.World.StagesShowOnlyWhatToHit", WorldFlags)
bool FEFPStageAims::RunTest(const FString&)
{
	// Every stage but the bosses (the user, 11-18, and v2 principle 1 for region 2 too): the supports to kick wear
	// hazard bands, the dressing-only blocks (decor crates and the like) are gone, and a painted work zone frames the
	// lot without touching the physics, on the ground (never out over the water). v5 (2026-11-21): the keys are the
	// two bottom posts' sets, a lower floor (1-2, 2-4: banded round its edge), the katana's three posts; 2-2's are its
	// four tanks.
	struct FWant { int32 Stage, Keys, Drums; bool bGlass; };
	const FWant Wants[] = {
		// (11-26: +1 for 1-1's back tower's floor, +2 for 1-3..2-4's front and back towers' floors; 1-2: two towers' first
		// floors, glass lookout decks; 2-4: the glass rooms; 11-27: 1-3's two wooden stringers under its bridge)
		{ 0, 5, 0, false }, { 1, 2, 0, true }, { 2, 8, 0, false }, { 3, 6, 0, false },
		// (2026-12-03: 1-6..1-10 of those buildings - their keys add up; glass where a watchtower stands)
		{ 5, 5, 0, true }, { 6, 10, 0, false }, { 7, 3, 0, true }, { 8, 10, 0, false }, { 9, 6, 0, true },
	};
	for (const FWant& Want : Wants)
	{
		const int32 Stage = Want.Stage;
		const FEFPStageDef& S = EFPStages::Get(Stage);
		TestTrue(*FString::Printf(TEXT("%s paints its zone"), *S.Code), S.bZone);
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		int32 Keys = 0;
		for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
			if (const AEFPBlock* Bl = Cast<AEFPBlock>(B))
			{
				if (!Want.bGlass)
					TestNotEqual(*FString::Printf(TEXT("%s %s: no glass"), *S.Code, *Bl->GetName()), (int32)Bl->GetMaterialKind(), (int32)EBlockMaterial::Glass);
				TestFalse(*FString::Printf(TEXT("%s %s: no decor crate"), *S.Code, *Bl->GetName()), Bl->GetActorNameOrLabel().StartsWith(TEXT("Crate")));
				if (Bl->IsKeyMarked()) Keys++;
				// (three rings round a post, three stripes of four sides round a floor's edge)
				const bool bFloor = Bl->GetSizeM().Y < FMath::Min(Bl->GetSizeM().X, Bl->GetSizeM().Z);
				TestEqual(*FString::Printf(TEXT("%s %s band"), *S.Code, *Bl->GetName()), Bl->GetTrims().Num(), Bl->IsKeyMarked() ? (bFloor ? 12 : 3) : 0);
				for (const UStaticMeshComponent* T : Bl->GetTrims()) TestFalse(TEXT("band never collides"), T->IsCollisionEnabled());
			}
		TestEqual(*FString::Printf(TEXT("%s banded supports"), *S.Code), Keys, Want.Keys);
		TestEqual(*FString::Printf(TEXT("%s drums"), *S.Code), S.Explosives.Num(), Want.Drums);
		// The zone: painted, no collision, and everything in the stage stands inside it.
		const FBox2D Zone = AEFPStage::ZoneBounds(S);
		int32 Paint = 0;
		TInlineComponentArray<UStaticMeshComponent*> Comps(W.Stage);
		for (const UStaticMeshComponent* C : Comps)
			if (C->GetName().StartsWith(TEXT("Zone_")))
			{
				Paint++;
				TestFalse(TEXT("zone paint never collides"), C->IsCollisionEnabled());
				TestTrue(TEXT("zone paint lies flat on the quay"), C->Bounds.Origin.Z - C->Bounds.BoxExtent.Z > -0.1 && C->Bounds.Origin.Z + C->Bounds.BoxExtent.Z < 2.0);
			}
		const TArray<FBox2D> Boxes = AEFPStage::ZoneBoxes(S);
		TestEqual(*FString::Printf(TEXT("%s zone paint (5 a zone, a zone an island)"), *S.Code), Paint, 5 * Boxes.Num());
		TestEqual(*FString::Printf(TEXT("%s a zone an island"), *S.Code), Boxes.Num(), FMath::Max(1, S.Islands.Num()));
		for (const AEFPDamageableBody* B : W.Stage->GetBodies())
		{
			const FVector L = W.Stage->GetActorTransform().InverseTransformPosition(B->GetActorLocation()) / EFP::M; // UE axes, m
			TestTrue(*FString::Printf(TEXT("%s %s inside the zone"), *S.Code, *B->GetName()), Zone.IsInside(FVector2D(L.Y, L.X)));
		}
		// On the ground under each zone: its island's flat (a trace straight down at each corner meets ground at y 0, not
		// the sea at -2).
		for (const FBox2D& ZB : Boxes)
		for (const FVector2D& K : { ZB.Min, ZB.Max, FVector2D(ZB.Min.X, ZB.Max.Y), FVector2D(ZB.Max.X, ZB.Min.Y) })
		{
			FHitResult Hit;
			FCollisionObjectQueryParams Q;
			Q.AddObjectTypesToQuery(EFPCollision::Ground);
			const bool bHit = W.World->LineTraceSingleByObjectType(Hit, W.Stage->SpecToWorld(FVector(K.X, 1, K.Y)),
				W.Stage->SpecToWorld(FVector(K.X, -5, K.Y)), Q);
			TestTrue(*FString::Printf(TEXT("%s zone corner (%.1f, %.1f) on the ground"), *S.Code, K.X, K.Y),
				bHit && FMath::Abs(Hit.ImpactPoint.Z - W.Stage->GetActorLocation().Z) < 5.0);
		}
	}
	TestFalse(TEXT("1-5 keeps its ground bare"), EFPStages::Get(4).bZone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPSeaIsWater, "EFP.World.SeaWearsTheOceanMaterial", WorldFlags)
bool FEFPSeaIsWater::RunTest(const FString&)
{
	const UMaterialInterface* Ocean = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_Ocean.M_EFP_Ocean"));
	if (!TestNotNull(TEXT("ocean material"), Ocean)) return false;
	FEFPTestWorld W;
	W.Stage->BuildStage(0);
	bool bFound = false;
	TInlineComponentArray<UStaticMeshComponent*> Comps(W.Stage);
	for (const UStaticMeshComponent* C : Comps)
		if (C->GetName() == TEXT("Sea"))
		{
			bFound = true;
			TestTrue(TEXT("ocean on the sea"), C->GetMaterial(0) == Ocean);
			TestTrue(TEXT("out to the horizon"), C->Bounds.BoxExtent.X > 9000.0 * EFP::M);
		}
	TestTrue(TEXT("sea there"), bFound);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPRingOut, "EFP.World.TargetInTheSeaDiesAtOnce", WorldFlags)
bool FEFPRingOut::RunTest(const FString&)
{
	FEFPTestWorld W;
	W.Stage->BuildStage(5); // 1-6, two islands with the sea between (2-1's harbour until 2026-12-03)
	W.Step(0.1f);
	int32 RingOuts = 0;
	W.Stage->OnRingOut.AddLambda([&](AEFPTarget*) { RingOuts++; });
	for (AEFPDamageableBody* B : TArray<TObjectPtr<AEFPDamageableBody>>(W.Stage->GetBodies()))
		if (AEFPTarget* T = Cast<AEFPTarget>(B))
		{
			// Into the water between the two islands (x ±14), below y -1.
			T->SetActorLocation(W.Stage->SpecToWorld(FVector(0, -1.5f, 0)), false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
	W.Step(0.1f);
	TestEqual(TEXT("ring-outs"), RingOuts, 1);
	TestEqual(TEXT("left"), W.Stage->RemainingTargets(), 5); // (1-6: the hideout's three and the tower's three)
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPTwoIslands, "EFP.World.TwoIslandsWithTheSeaBetween", WorldFlags)
bool FEFPTwoIslands::RunTest(const FString&)
{
	// 1-6 and 1-9 (2026-12-03, the user: "무인도가 중간 크기 무인도 2개라던가"): two middle-sized islands, a building
	// on each - flat at 0 round each one's middle, the sea at -2 between them, a beach on each, a zone each and every
	// palm, rock and bush clear of what is to be hit. (Region 2's harbour test stood here until it went, the same day.)
	int32 TwoIslandStages = 0;
	for (int32 Stage = 0; Stage < EFPStages::Num(); Stage++)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		if (S.Islands.Num() < 2) continue;
		TwoIslandStages++;
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		auto GroundY = [&](float X, float Z)
		{
			FHitResult Hit;
			FCollisionObjectQueryParams Q;
			Q.AddObjectTypesToQuery(EFPCollision::Ground);
			const FVector From = W.Stage->SpecToWorld(FVector(X, 30, Z)), To = W.Stage->SpecToWorld(FVector(X, -30, Z));
			return W.World->LineTraceSingleByObjectType(Hit, From, To, Q)
				? (float)(W.Stage->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint).Z / EFP::M) : -100.f;
		};
		const FEFPIslandDef& A = S.Islands[0];
		const FEFPIslandDef& B = S.Islands[1];
		for (const FEFPIslandDef& I : S.Islands)
		{
			TestNearlyEqual(*FString::Printf(TEXT("%s flat at an island's middle (%.0f, %.0f)"), *S.Code, I.X, I.Z), GroundY(I.X, I.Z), 0.f, 0.02f);
			TestEqual(*FString::Printf(TEXT("%s the height there"), *S.Code), AEFPStage::GroundHeightM(S, I.X, I.Z), 0.f);
			TestTrue(*FString::Printf(TEXT("%s middle-sized"), *S.Code), I.FlatM < 10.f);
		}
		const float MidX = (A.X + B.X) * 0.5f, MidZ = (A.Z + B.Z) * 0.5f;
		TestNearlyEqual(*FString::Printf(TEXT("%s the sea between"), *S.Code), GroundY(MidX, MidZ), -2.f, 0.05f);
		TestTrue(*FString::Printf(TEXT("%s under the sea between, by the numbers"), *S.Code), AEFPStage::GroundHeightM(S, MidX, MidZ) < -2.f);
		TestNearlyEqual(*FString::Printf(TEXT("%s the open sea"), *S.Code), GroundY(0.f, 60.f), -2.f, 0.05f);
		int32 Islands = 0;
		TInlineComponentArray<UPrimitiveComponent*> Comps(W.Stage);
		const TArray<FBox2D> Zones = AEFPStage::ZoneBoxes(S);
		for (const UPrimitiveComponent* C : Comps)
		{
			const FString Name = C->GetName();
			if (Name.StartsWith(TEXT("Island")) && !Name.StartsWith(TEXT("IslandProp")))
			{
				Islands++;
				TestEqual(TEXT("an island is ground"), (int32)C->GetCollisionObjectType(), (int32)EFPCollision::Ground);
			}
			if (Name.StartsWith(TEXT("Palm_")) || Name.StartsWith(TEXT("Rock_")) || Name.StartsWith(TEXT("Bush_")))
			{
				TestFalse(*FString::Printf(TEXT("%s %s never collides"), *S.Code, *Name), C->IsCollisionEnabled());
				const FVector L = W.Stage->GetActorTransform().InverseTransformPosition(C->GetComponentLocation()) / EFP::M;
				if (Name.StartsWith(TEXT("Palm_")))
					for (const FBox2D& Z : Zones)
						TestFalse(*FString::Printf(TEXT("%s %s stands outside the zones"), *S.Code, *Name), Z.IsInside(FVector2D(L.Y, L.X)));
			}
		}
		TestEqual(*FString::Printf(TEXT("%s two island meshes"), *S.Code), Islands, 2);
		W.Stage->ClearStage();
	}
	TestEqual(TEXT("1-6 and 1-9"), TwoIslandStages, 2);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPRegion1Island, "EFP.World.Region1IsADesertIsland", WorldFlags)
bool FEFPRegion1Island::RunTest(const FString&)
{
	// Region 1 stands on a sand island now (the user, 11-18: "지역 1 항구 대체"): no quay, containers or crane; the
	// ground is flat at 0 round the structure and runs down a beach into the sea; the palms, rocks and bushes never
	// collide and stand clear of the work zone.
	TestEqual(TEXT("flat at the centre"), AEFPStage::IslandHeightM(0.f, 0.f), 0.f);
	TestEqual(TEXT("flat 29 m out"), AEFPStage::IslandHeightM(0.f, -29.f), 0.f);
	for (int32 J = 0; J < 16; J++)
	{
		const float A = UE_TWO_PI * J / 16.f;
		TestTrue(TEXT("under the sea 80 m out, every way"), AEFPStage::IslandHeightM(80.f * FMath::Cos(A), 80.f * FMath::Sin(A)) < -2.f);
	}
	// (every stage on the one big island: 1-6 and 1-9 stand on two middle-sized ones, EFP.World.TwoIslands)
	for (int32 Stage = 0; Stage < EFPStages::Num(); Stage++)
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		if (S.Islands.Num() > 0) continue;
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		bool bIsland = false;
		int32 Palms = 0;
		TInlineComponentArray<UPrimitiveComponent*> Comps(W.Stage);
		for (const UPrimitiveComponent* C : Comps)
		{
			const FString Name = C->GetName();
			TestFalse(*FString::Printf(TEXT("%s: no harbour (%s)"), *S.Code, *Name),
				Name.StartsWith(TEXT("Quay")) || Name.StartsWith(TEXT("Container")) || Name.StartsWith(TEXT("Crane")));
			if (Name == TEXT("Island"))
			{
				bIsland = true;
				TestEqual(TEXT("the island is ground"), (int32)C->GetCollisionObjectType(), (int32)EFPCollision::Ground);
			}
			if (Name.StartsWith(TEXT("Palm_")) || Name.StartsWith(TEXT("Rock_")) || Name.StartsWith(TEXT("Bush_")))
			{
				if (Name.StartsWith(TEXT("Palm_"))) Palms++;
				TestFalse(*FString::Printf(TEXT("%s %s never collides"), *S.Code, *Name), C->IsCollisionEnabled());
				const FVector L = W.Stage->GetActorTransform().InverseTransformPosition(C->GetComponentLocation()) / EFP::M;
				const FBox2D Zone = AEFPStage::ZoneBounds(S);
				TestFalse(*FString::Printf(TEXT("%s %s stands outside the zone"), *S.Code, *Name),
					Name.StartsWith(TEXT("Palm_")) && Zone.ExpandBy(4.f).IsInside(FVector2D(L.Y, L.X)));
			}
		}
		TestTrue(*FString::Printf(TEXT("%s on the island"), *S.Code), bIsland);
		TestEqual(*FString::Printf(TEXT("%s palms"), *S.Code), Palms, 11);

		// Down onto the ground: the flat at 0 by the structure, the sea out beyond the beach.
		auto GroundAt = [&](float X, float Z)
		{
			FHitResult Hit;
			FCollisionObjectQueryParams Q;
			Q.AddObjectTypesToQuery(EFPCollision::Ground);
			const FVector From = W.Stage->SpecToWorld(FVector(X, 50, Z)), To = W.Stage->SpecToWorld(FVector(X, -50, Z));
			return W.World->LineTraceSingleByObjectType(Hit, From, To, Q) ? (float)(W.Stage->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint).Z / EFP::M) : -100.f;
		};
		TestNearlyEqual(*FString::Printf(TEXT("%s ground by the structure"), *S.Code), GroundAt(3.f, -20.f), 0.f, 0.02f);
		TestNearlyEqual(*FString::Printf(TEXT("%s ground at the flat's edge"), *S.Code), GroundAt(-28.f, 5.f), 0.f, 0.02f);
		TestNearlyEqual(*FString::Printf(TEXT("%s the sea out there"), *S.Code), GroundAt(0.f, 90.f), -2.f, 0.05f);
		const float Beach = GroundAt(0.f, 36.f);
		TestTrue(*FString::Printf(TEXT("%s the beach goes down (%.2f m)"), *S.Code, Beach), Beach < -0.05f && Beach > -2.05f);
		W.Stage->ClearStage();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPIslandStoneIsRock, "EFP.World.IslandStoneIsRockAndPlanks", WorldFlags)
bool FEFPIslandStoneIsRock::RunTest(const FString&)
{
	// On the island stone wears the pack's rocks and wood decks its plank deck; the harbour keeps its steel.
	auto MeshesOf = [](const AEFPBlock* B)
	{
		TSet<FString> Out;
		for (const UStaticMeshComponent* L : B->GetLooks())
			if (L && L->GetStaticMesh()) Out.Add(L->GetStaticMesh()->GetName());
		return Out;
	};
	for (const int32 Stage : { 0, 1, 2, 3, 6, 8 })
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		for (AEFPDamageableBody* Body : W.Stage->GetBodies())
		{
			const AEFPBlock* B = Cast<AEFPBlock>(Body);
			if (!B) continue;
			const TSet<FString> M = MeshesOf(B);
			const FString What = FString::Printf(TEXT("%s %s"), *S.Code, *B->GetName());
			if (S.Region == 1 && B->GetMaterialKind() == EBlockMaterial::Stone)
				TestTrue(*(What + TEXT(" is rock")), M.Contains(TEXT("SM_rock_01")) || M.Contains(TEXT("SM_rock_02")));
			// (2026-11-26: a slender lying block is a girder, the log bundle on its side; a deck is planks on a log frame)
			const bool bGirder = EFPShape::IsBeam(B->GetSizeM());
			if (S.Region == 1 && B->GetMaterialKind() == EBlockMaterial::Wood && bGirder)
				TestTrue(*(What + TEXT(" is a log girder")), M.Contains(TEXT("PillarLog3")) && !M.Contains(TEXT("SM_Modules_plank_04")));
			if (S.Region == 1 && B->GetMaterialKind() == EBlockMaterial::Wood && B->GetSizeM().Y < 0.5f && !bGirder)
				TestTrue(*(What + TEXT(" is island planks on a log frame")), M.Contains(TEXT("SM_Modules_plank_04")) && M.Contains(TEXT("PillarLog1")));
			if (S.Region == 1 && B->GetMaterialKind() == EBlockMaterial::Stone)
				TestTrue(*(What + TEXT(" lies on a log frame")), M.Contains(TEXT("PillarLog1")));
			if (S.Region == 2 && B->GetMaterialKind() == EBlockMaterial::Stone)
				TestFalse(*(What + TEXT(" stays steel")), M.Contains(TEXT("SM_rock_01")) || M.Contains(TEXT("SM_rock_02")));
		}
		W.Stage->ClearStage();
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPIslandCrew, "EFP.World.IslandCrewIsTheCursedDead", WorldFlags)
bool FEFPIslandCrew::RunTest(const FString&)
{
	// Region 1's villains are City of Brass's cursed dead (the user, 11-18: the troopers didn't suit the island);
	// region 2 keeps the Sci-Fi Troopers. Every villain wears its own materials only (the glowing overlay came off
	// again on 11-19), shows through walls (custom depth) until it is beaten, stands about its capsule's height and
	// can go limp (a physics asset).
	for (const int32 Stage : { 0, 3, 5 })
	{
		const FEFPStageDef& S = EFPStages::Get(Stage);
		FEFPTestWorld W;
		W.Stage->BuildStage(Stage);
		W.Step(0.1f);
		AEFPTarget* Any = nullptr;
		for (AEFPDamageableBody* B : W.Stage->GetBodies())
		{
			AEFPTarget* T = Cast<AEFPTarget>(B);
			if (!T || T->GetKind() == ETargetKind::WeakPoint) continue;
			Any = T;
			USkeletalMeshComponent* V = T->GetVillain();
			const FString What = FString::Printf(TEXT("%s %s"), *S.Code, *T->GetActorNameOrLabel());
			if (!TestNotNull(*(What + TEXT(" has a body")), V->GetSkeletalMeshAsset())) continue;
			const FString Path = V->GetSkeletalMeshAsset()->GetPathName();
			if (S.Region == 1) TestTrue(*(What + TEXT(" is one of the cursed dead")), Path.StartsWith(TEXT("/Game/CityofBrass_Enemies/")));
			else TestTrue(*(What + TEXT(" is a Sci-Fi Trooper")), Path.Contains(TEXT("Sci-FI_Troopers_Collection")));
			TestNotNull(*(What + TEXT(" can go limp")), V->GetPhysicsAsset());
			TestNull(*(What + TEXT(" wears no glow")), V->GetOverlayMaterial());
			TestTrue(*(What + TEXT(" shows through walls")), T->ShowsThroughWalls());
			// stands about as tall as its capsule (1.6 m × size), give or take a hat
			const float Want = 160.f * AEFPTarget::SizeMultiplier(T->GetKind());
			const float Tall = V->Bounds.GetBox().GetSize().Z;
			TestTrue(*FString::Printf(TEXT("%s stands about its capsule's height (%.0f cm, want %.0f)"), *What, Tall, Want), Tall > Want * 0.6f && Tall < Want * 1.6f);
		}
		if (TestNotNull(*(S.Code + TEXT(" has villains")), Any))
		{
			Any->ApplyAreaDamage(1000.f, FVector::ForwardVector, true);
			TestTrue(TEXT("beaten"), Any->IsBroken());
			TestFalse(TEXT("no silhouette once beaten"), Any->ShowsThroughWalls() || Any->GetVillain()->bRenderCustomDepth);
		}
		W.Stage->ClearStage();
	}
	return true;
}

#endif
