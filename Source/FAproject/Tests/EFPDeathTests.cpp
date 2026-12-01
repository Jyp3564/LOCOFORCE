// How a villain meets what kills it (2026-11-19, the user): it sees a blow coming and shields itself, goes down under a
// crush holding its guard up, is thrown back from where a direct blow struck it, and every death ends in the same
// vertex collapse. Headless world on 1-1 (Target_C stands alone on the ground at x 7.5).
// Run: Automation RunTests EFP.Death

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/EFPTestWorld.h"
#include "Destruction/EFPTarget.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPVillainAnimInstance.h"
#include "Core/EFPTuning.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsControlComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags DeathFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A grunt alone on the sand by 1-1 (the test's own: v5 stands all of 1-1's on the structure). */
	AEFPTarget* LoneVillain(FEFPTestWorld& W)
	{
		W.Stage->BuildStage(0);
		AEFPTarget* T = W.AddTarget(ETargetKind::Grunt, FVector(7.5f, 0, 0), TEXT("Target_C"));
		W.Step(0.6f);
		return T;
	}

	FVector Bone(const AEFPTarget* T, int32 MeshIndex)
	{
		const USkeletalMeshComponent* V = T->GetVillain();
		return MeshIndex == INDEX_NONE ? FVector::ZeroVector : V->GetBoneLocation(V->GetBoneName(MeshIndex));
	}

	float HalfHeight(const AEFPTarget* T) { return Cast<UCapsuleComponent>(T->GetBody())->GetScaledCapsuleHalfHeight(); }

	/** The physics body a rig bone moves with (it, or the nearest bone up from it that has one). */
	FBodyInstance* BodyOf(const AEFPTarget* T, int32 MeshIndex)
	{
		const USkeletalMeshComponent* V = T->GetVillain();
		for (int32 B = MeshIndex; B != INDEX_NONE; B = V->GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(B))
			if (FBodyInstance* BI = V->GetBodyInstance(V->GetBoneName(B))) return BI;
		return nullptr;
	}

	/** Where a part of the body is: the middle of its body (a bone's own position is a joint the ragdoll pins). */
	FVector Part(const AEFPTarget* T, int32 MeshIndex)
	{
		const FBodyInstance* BI = BodyOf(T, MeshIndex);
		return BI ? BI->GetCOMPosition() : Bone(T, MeshIndex);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathCrushBrace, "EFP.Death.SeesTheBlockFallingShieldsItsHeadAndIsCrushedUnderIt", DeathFlags)
bool FEFPDeathCrushBrace::RunTest(const FString&)
{
	FEFPTestWorld W;
	AEFPTarget* C = LoneVillain(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	const UEFPVillainAnimInstance* Anim = C->GetVillainAnim();
	if (!TestNotNull(TEXT("the villain's own anim instance"), Anim) || !TestTrue(TEXT("its rig is found"), Anim->GetRig().bValid)) return false;
	const FEFPVillainRig& Rig = Anim->GetRig();
	const FVector Mid = C->GetActorLocation();
	const float HH = HalfHeight(C);
	const float StandZ = C->GetVillain()->Bounds.Origin.Z;
	AEFPBlock* Block = AEFPTarget::LaunchBlock(W.Stage, Mid + FVector(0, 0, HH + 450.0), FVector(0, 0, -100.0), FVector(1.4f, 1.f, 1.4f), EBlockMaterial::Stone);
	if (!TestNotNull(TEXT("the block"), Block)) return false;
	Block->DelayArming(30.f); // (it stays whole: whether the body holds it up shows)

	// Before it lands: up goes the guard, over the head, hands above it, eyes on the block.
	float PeakGuard = 0.f, PeakLook = 0.f, HandsOverHead = -1e6f, LookDot = -1.f;
	bool bOverhead = false;
	for (int32 I = 0; I < 150 && !C->IsBroken(); I++)
	{
		W.Frame();
		if (C->IsBroken()) break;
		PeakGuard = FMath::Max(PeakGuard, C->GetGuard());
		PeakLook = FMath::Max(PeakLook, C->GetLook());
		bOverhead |= C->GetGuard() > 0.5f && C->IsGuardOverhead();
		if (C->GetGuard() > 0.8f)
		{
			const float HeadZ = Bone(C, Rig.Head).Z;
			HandsOverHead = FMath::Max(HandsOverHead, FMath::Min(Bone(C, Rig.Hand[0]).Z, Bone(C, Rig.Hand[1]).Z) - HeadZ);
			const FTransform HeadXf = C->GetVillain()->GetBoneTransform(C->GetVillain()->GetBoneName(Rig.Head));
			const FVector Face = HeadXf.GetRotation().RotateVector(Rig.HeadForward).GetSafeNormal();
			LookDot = FMath::Max(LookDot, (float)(Face | (Block->GetActorLocation() - HeadXf.GetLocation()).GetSafeNormal()));
		}
	}
	TestTrue(FString::Printf(TEXT("it raised its guard in time (peak %.2f)"), PeakGuard), PeakGuard > 0.8f);
	TestTrue(FString::Printf(TEXT("and looked at it (peak %.2f)"), PeakLook), PeakLook > 0.9f);
	TestTrue(TEXT("over its head (something falling)"), bOverhead);
	TestTrue(FString::Printf(TEXT("hands up over the head (%.0f cm above it)"), HandsOverHead), HandsOverHead > 0.f);
	TestTrue(FString::Printf(TEXT("face turned up to the block (cos %.2f)"), LookDot), LookDot > 0.5f);

	// It is crushed: down under the block, still bracing (muscles toward the guard), the block never held up by it.
	if (!TestTrue(TEXT("beaten"), C->IsBroken())) return false;
	TestEqual(TEXT("crushed"), (int32)C->GetDeath(), (int32)EEFPDeath::Crushed);
	TestTrue(TEXT("its muscles hold its guard for a moment"), C->FindComponentByClass<UPhysicsControlComponent>() != nullptr && C->GetMuscle() > 0.9f);
	TestTrue(FString::Printf(TEXT("copies of the blocks round it (%d)"), C->NumCrushers()), C->NumCrushers() >= 1);
	W.Step(1.2f);
	const float DownBy = StandZ - C->GetVillain()->Bounds.Origin.Z;
	TestTrue(FString::Printf(TEXT("pressed down (%.0f cm)"), DownBy), DownBy > 0.35f * HH);
	const float BlockBottom = Block->GetActorLocation().Z - 50.0 * Block->GetActorScale3D().Z;
	const float Ground = Mid.Z - HH;
	TestTrue(FString::Printf(TEXT("the block went down onto the ground, not onto the body (%.0f cm up)"), BlockBottom - Ground), BlockBottom - Ground < 15.f);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathFrontGuard, "EFP.Death.GuardsItsFaceFromABlockThrownAtIt", DeathFlags)
bool FEFPDeathFrontGuard::RunTest(const FString&)
{
	FEFPTestWorld W;
	AEFPTarget* C = LoneVillain(W);
	if (!TestNotNull(TEXT("target C"), C) || !C->GetVillainAnim()) return false;
	const FEFPVillainRig& Rig = C->GetVillainAnim()->GetRig();
	const FVector Mid = C->GetActorLocation();
	const float HH = HalfHeight(C);
	const FVector Dir(0, 1, 0);
	AEFPBlock* Block = AEFPTarget::LaunchBlock(W.Stage, Mid - Dir * 600.0 + FVector(0, 0, 0.35 * HH + 90.0), Dir * 1400.0, FVector(0.9f), EBlockMaterial::Stone);
	float PeakGuard = 0.f, HandsAhead = -1e6f;
	bool bFront = false;
	for (int32 I = 0; I < 60 && !C->IsBroken(); I++)
	{
		W.Frame();
		if (C->IsBroken() || !Block) break;
		PeakGuard = FMath::Max(PeakGuard, C->GetGuard());
		bFront |= C->GetGuard() > 0.3f && !C->IsGuardOverhead();
		if (C->GetGuard() > 0.5f)
		{
			// the hands between the face and the block
			const FVector Head = Bone(C, Rig.Head);
			const FVector ToBlock = (Block->GetActorLocation() - Head).GetSafeNormal2D();
			HandsAhead = FMath::Max(HandsAhead, (float)FMath::Min((Bone(C, Rig.Hand[0]) - Head) | ToBlock, (Bone(C, Rig.Hand[1]) - Head) | ToBlock));
		}
	}
	TestTrue(FString::Printf(TEXT("it got a guard up (peak %.2f)"), PeakGuard), PeakGuard > 0.5f);
	TestTrue(TEXT("a guard before the face (something coming at it)"), bFront);
	TestTrue(FString::Printf(TEXT("hands out toward the block (%.0f cm ahead of the head)"), HandsAhead), HandsAhead > 5.f);
	W.Step(0.5f);
	TestTrue(TEXT("beaten by it"), C->IsBroken());
	TestEqual(TEXT("struck straight on"), (int32)C->GetDeath(), (int32)EEFPDeath::Struck);
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathNearMiss, "EFP.Death.NoGuardForSomethingThatWillMissIt", DeathFlags)
bool FEFPDeathNearMiss::RunTest(const FString&)
{
	FEFPTestWorld W;
	AEFPTarget* C = LoneVillain(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	const FVector Mid = C->GetActorLocation();
	AEFPTarget::LaunchBlock(W.Stage, Mid + FVector(0, 260.0, 400.0), FVector::ZeroVector, FVector(0.6f), EBlockMaterial::Wood);
	float Peak = 0.f;
	for (int32 I = 0; I < 75; I++) { W.Frame(); Peak = FMath::Max(Peak, C->GetGuard()); }
	TestTrue(FString::Printf(TEXT("a block falling 2.6 m off is no threat (guard %.2f)"), Peak), Peak < 0.05f);
	TestFalse(TEXT("untouched"), C->IsBroken());
	W.Stage->ClearStage();
	return true;
}

namespace
{
	/** Strikes Target_C at Fraction of its half height (from its middle) going +Y; returns how far ahead along +Y the
	 *  Lead bone got of the Trail bone in the first 0.12 s (cm). */
	bool StrikeAndMeasure(FAutomationTestBase& Test, float Fraction, EEFPStruckPart WantPart,
		TFunctionRef<int32(const FEFPVillainRig&)> Lead, TFunctionRef<int32(const FEFPVillainRig&)> Trail, float& OutLead)
	{
		FEFPTestWorld W;
		AEFPTarget* C = LoneVillain(W);
		if (!C || !C->GetVillainAnim()) return false;
		const FEFPVillainRig& Rig = C->GetVillainAnim()->GetRig();
		const FVector Dir(0, 1, 0);
		C->GetVillain()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		W.Frame();
		C->StrikeAt(C->GetActorLocation() + FVector(0, 0, Fraction * HalfHeight(C)) - Dir * 60.0, Dir);
		Test.TestEqual(TEXT("struck"), (int32)C->GetDeath(), (int32)EEFPDeath::Struck);
		Test.TestEqual(TEXT("where"), (int32)C->GetStruckPart(), (int32)WantPart);
		// (bodies exist from the blow on: measure from there)
		const FVector L0 = Part(C, Lead(Rig)), T0 = Part(C, Trail(Rig));
		// (diagnostics: how far the struck joint has bent from where it was)
		USkeletalMeshComponent* V = C->GetVillain();
		const FName Struck = C->GetStruckBone();
		const FBodyInstance* SB = V->GetBodyInstance(Struck);
		const FName ParentBone = V->GetBoneName(V->GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(V->GetBoneIndex(Struck)));
		const FBodyInstance* PB = BodyOf(C, V->GetBoneIndex(ParentBone));
		auto Rel = [&] { return SB && PB ? PB->GetUnrealWorldTransform().GetRotation().Inverse() * SB->GetUnrealWorldTransform().GetRotation() : FQuat::Identity; };
		const FQuat Rel0 = Rel();
		for (int32 I = 0; I < 6; I++)
		{
			W.Frame();
			Test.AddInfo(FString::Printf(TEXT("f%d part %d bone %s muscle %.2f | struck joint bent %.1f deg | lead %.1f"),
				I, (int32)C->GetVillainAnim()->GetInput().Part, *Struck.ToString(), C->GetMuscle(),
				FMath::RadiansToDegrees(Rel().AngularDistance(Rel0)), (float)(((Part(C, Lead(Rig)) - L0) - (Part(C, Trail(Rig)) - T0)) | Dir)));
		}
		W.Step(0.12f - 6 * 0.02f);
		OutLead = (float)(((Part(C, Lead(Rig)) - L0) - (Part(C, Trail(Rig)) - T0)) | Dir);
		Test.TestTrue(TEXT("its muscles still drive it"), C->GetMuscle() > 0.5f);
		W.Stage->ClearStage();
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathStruckPart, "EFP.Death.StruckPartIsThrownBackFirst", DeathFlags)
bool FEFPDeathStruckPart::RunTest(const FString&)
{
	// Struck in the head: the head snaps back ahead of the hips. Swept at the legs: the feet go ahead of the head.
	float HeadLead = 0.f, FeetLead = 0.f, ChestLead = 0.f;
	if (!StrikeAndMeasure(*this, 0.82f, EEFPStruckPart::Head, [](const FEFPVillainRig& R) { return R.Head; },
		[](const FEFPVillainRig& R) { return R.Pelvis; }, HeadLead)) return false;
	TestTrue(FString::Printf(TEXT("head struck: the head leads the hips by %.0f cm"), HeadLead), HeadLead > 8.f);
	if (!StrikeAndMeasure(*this, 0.35f, EEFPStruckPart::Chest, [](const FEFPVillainRig& R) { return R.Spine[2]; },
		[](const FEFPVillainRig& R) { return R.Foot[0]; }, ChestLead)) return false;
	TestTrue(FString::Printf(TEXT("chest struck: the chest leads the feet by %.0f cm"), ChestLead), ChestLead > 12.f);
	if (!StrikeAndMeasure(*this, -0.6f, EEFPStruckPart::Legs, [](const FEFPVillainRig& R) { return R.Foot[1]; },
		[](const FEFPVillainRig& R) { return R.Head; }, FeetLead)) return false;
	TestTrue(FString::Printf(TEXT("legs struck: the feet lead the head by %.0f cm"), FeetLead), FeetLead > 12.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathMuscles, "EFP.Death.MusclesHoldThenLetGo", DeathFlags)
bool FEFPDeathMuscles::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	FEFPTestWorld W;
	AEFPTarget* C = LoneVillain(W);
	if (!TestNotNull(TEXT("target C"), C)) return false;
	C->StrikeAt(C->GetActorLocation() - FVector(0, 60, 0), FVector(0, 1, 0));
	TestNotNull(TEXT("Physics Control drives the body"), C->FindComponentByClass<UPhysicsControlComponent>());
	W.Step(T.MuscleHold * 0.5f);
	TestTrue(FString::Printf(TEXT("held at first (%.2f)"), C->GetMuscle()), C->GetMuscle() > 0.99f);
	W.Step(T.MuscleHold * 0.5f + T.MuscleFade * 0.5f);
	TestTrue(FString::Printf(TEXT("letting go (%.2f)"), C->GetMuscle()), C->GetMuscle() > 0.f && C->GetMuscle() < 0.9f);
	W.Step(T.MuscleFade * 0.5f + 0.1f);
	TestEqual(TEXT("limp"), C->GetMuscle(), 0.f);
	TestNull(TEXT("the controls gone"), C->FindComponentByClass<UPhysicsControlComponent>());
	W.Stage->ClearStage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEFPDeathCollapse, "EFP.Death.EveryDeathPoursAwayInAVertexCollapse", DeathFlags)
bool FEFPDeathCollapse::RunTest(const FString&)
{
	const FEFPTuning& T = FEFPTuning::Get();
	for (int32 Way = 0; Way < 3; Way++)
	{
		FEFPTestWorld W;
		AEFPTarget* C = LoneVillain(W);
		if (!TestNotNull(TEXT("target C"), C)) return false;
		if (Way == 0) C->ApplyAreaDamage(1.0e6f, FVector::ZeroVector, true);           // as by a fall
		else if (Way == 1) C->StrikeAt(C->GetActorLocation() - FVector(0, 60, 0), FVector(0, 1, 0)); // a blow
		else C->ApplyAreaDamage(1.0e6f, FVector(1, 0, 0), true);                         // a blast
		const TCHAR* Name = Way == 0 ? TEXT("limp") : Way == 1 ? TEXT("struck") : TEXT("blown");
		TestEqual(*FString::Printf(TEXT("%s: how"), Name), (int32)C->GetDeath(), (int32)(Way == 0 ? EEFPDeath::Limp : Way == 1 ? EEFPDeath::Struck : EEFPDeath::Blown));
		TWeakObjectPtr<AEFPTarget> Weak(C);
		if (!TestTrue(*FString::Printf(TEXT("%s: starts to go after its ragdoll time"), Name),
			W.StepUntil(T.RagdollLifetime + 0.3f, [&] { return !Weak.IsValid() || Weak->IsVanishing(); }))) return false;
		if (!TestTrue(*FString::Printf(TEXT("%s: still there as it starts"), Name), Weak.IsValid())) return false;
		// Every material slot collapses (the materials have the vertex collapse wired in).
		const USkeletalMeshComponent* V = C->GetVillain();
		int32 Wired = 0;
		W.Step(T.CollapseTime * 0.5f);
		for (int32 I = 0; I < V->GetNumMaterials(); I++)
		{
			const UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(V->GetMaterial(I));
			float Intensity = 0.f, Radius = 0.f;
			if (M && M->GetScalarParameterValue(FName(TEXT("CollapseIntensity")), Intensity)
				&& M->GetScalarParameterValue(FName(TEXT("CollapseRadius")), Radius) && Intensity > 0.99f && Radius > 2.f) Wired++;
		}
		TestEqual(*FString::Printf(TEXT("%s: every material collapsing"), Name), Wired, V->GetNumMaterials());
		TestTrue(*FString::Printf(TEXT("%s: half way (%.2f)"), Name, C->GetCollapse()), C->GetCollapse() > 0.3f && C->GetCollapse() < 0.8f);
		W.Step(T.CollapseTime * 0.5f + 0.1f);
		TestFalse(*FString::Printf(TEXT("%s: gone"), Name), Weak.IsValid());
		W.Stage->ClearStage();
	}
	return true;
}

#endif
