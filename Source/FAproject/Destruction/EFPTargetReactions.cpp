// AEFPTarget, continued: how a villain meets what kills it (2026-11-19, the user).
//  - Seeing it coming: something that will reach it soon (a block on its falling arc, a flying body, the kick on its
//    line) makes it look at it and raise its guard - over the head against something falling on it, before the face
//    against something coming at it - crouching and drawing away (EFPVillainAnimInstance's brace). It does no good.
//  - What beat it: the kick or a flying body striking it (struck), something coming down on it (crushed), a blast
//    (blown), or nothing to fly from - a fall (limp).
//  - Going down: a ragdoll whose "muscles" (Epic's Physics Control plugin: parent-space controls toward the animated
//    pose) hold for a moment and let go - crushed, it goes down still holding its guard up; struck, it drives itself
//    into the struck pose with the struck part flung far back first; a fall only slumps. The blocks round it push the
//    body about through kinematic copies only the ragdoll touches, so a crushed one is pressed down under the block
//    while the blocks never feel the body (the stages play the same with or without it).
//  - The vanish, the same for every death: the body pours into a point at its middle (Vefects' vertex collapse).

#include "Destruction/EFPTarget.h"
#include "Destruction/EFPVillainAnimInstance.h"
#include "Destruction/EFPBlock.h"
#include "Stage/EFPStage.h"
#include "Player/EFPPlayer.h"
#include "Player/EFPKickComponent.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsControlComponent.h"
#include "PhysicsControlHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

namespace
{
	const FName MuscleSet(TEXT("Muscle"));

	float EaseOut(float X) { X = FMath::Clamp(X, 0.f, 1.f); return 1.f - (1.f - X) * (1.f - X); }
}

// ---------------------------------------------------------------------------------------------------------------------
// What hits it

void AEFPTarget::NoteContact(UPrimitiveComponent* OtherComp, const FHitResult& Hit, const FVector& NormalImpulse)
{
	if (Kind == ETargetKind::WeakPoint || !GetWorld()) return;
	// The strongest contact of the last moment: the one an impact that beats it is most likely from.
	const double Now = GetWorld()->GetTimeSeconds();
	const float Imp = NormalImpulse.Size();
	if (Now - LastContact.At > 0.1 || Imp >= LastContact.Impulse)
	{
		LastContact.Other = OtherComp;
		LastContact.Point = Hit.ImpactPoint;
		LastContact.OtherVelocity = OtherComp && OtherComp->IsSimulatingPhysics() ? OtherComp->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		LastContact.MyVelocity = Capsule->IsSimulatingPhysics() ? Capsule->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		LastContact.Impulse = Imp;
		// (a body the solver can't move takes nothing back: only this one's share of the speed)
		const float MyMass = Capsule->IsSimulatingPhysics() ? FMath::Max(1.f, Capsule->GetMass()) : 0.f;
		const float OtherMass = OtherComp && OtherComp->IsSimulatingPhysics() ? FMath::Max(1.f, OtherComp->GetMass()) : 0.f;
		LastContact.ImpactSpeed = Imp * ((MyMass > 0.f ? 1.f / MyMass : 0.f) + (OtherMass > 0.f ? 1.f / OtherMass : 0.f));
		LastContact.At = Now;
	}
}

void AEFPTarget::NoteKickAt(const FVector& InKickCenter, const FVector& Direction)
{
	KickCenter = InKickCenter;
	KickDir = Direction.GetSafeNormal();
	KickNotedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void AEFPTarget::StrikeAt(const FVector& Point, const FVector& Dir)
{
	if (bBroken) return;
	NoteKickAt(Point, Dir);
	AEFPDamageableBody::ApplyDamage(1.0e9f, Dir.GetSafeNormal());
}

AEFPBlock* AEFPTarget::LaunchBlock(AEFPStage* InStage, const FVector& At, const FVector& VelocityCmS, const FVector& SizeM,
	EBlockMaterial Material)
{
	UWorld* World = InStage ? InStage->GetWorld() : nullptr;
	if (!World) return nullptr;
	const FTransform Xf(FQuat::Identity, At, EFP::SizeToScale(SizeM));
	AEFPBlock* B = World->SpawnActorDeferred<AEFPBlock>(AEFPBlock::StaticClass(), Xf, InStage);
	B->Init(Material, SizeM);
	B->Bind(InStage);
	B->FinishSpawning(Xf);
	InStage->AdoptBody(B);
	if (UPrimitiveComponent* Body = B->GetBody())
	{
		Body->WakeRigidBody();
		Body->SetPhysicsLinearVelocity(VelocityCmS);
	}
	return B;
}

EEFPDeath AEFPTarget::ClassifyDeath(const FVector& HitDirection, FVector& OutPoint, FVector& OutDir, float& OutSpeed) const
{
	const FEFPTuning& T = Tuning();
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Mid = Capsule->GetComponentLocation();
	const float HH = Capsule->GetScaledCapsuleHalfHeight(), R = Capsule->GetScaledCapsuleRadius();
	const FVector Up = Capsule->GetUpVector();
	// Where P lands on the body: at its height (within the body), on the side it comes from, just under the capsule's
	// skin (the body inside is slimmer than the capsule).
	auto OnBody = [&](const FVector& P)
	{
		const FVector D = P - Mid;
		const double Z = FMath::Clamp((double)(D | Up), -(double)HH, (double)HH);
		const FVector Side = (D - Up * (D | Up)).GetSafeNormal();
		return Mid + Up * Z + Side * (0.6 * R);
	};
	OutSpeed = T.RagdollLaunchSpeed;
	// A fall (CheckFallDeath): limp, whatever it last touched.
	if (bFellToDeath)
	{
		OutPoint = Mid;
		OutDir = FVector::ZeroVector;
		return EEFPDeath::Limp;
	}
	// The kick, where it landed.
	if (Now - KickNotedAt < 0.05 && !KickDir.IsNearlyZero())
	{
		OutDir = KickDir;
		OutPoint = OnBody(KickCenter);
		return EEFPDeath::Struck;
	}
	// A blast, or a blow with a way but no place (a cut, the trooper's body): at the chest, from the side it came from.
	if (!HitDirection.IsNearlyZero())
	{
		OutDir = HitDirection.GetSafeNormal();
		OutPoint = OnBody(Mid + Up * (0.3f * HH) - OutDir * (2.f * R));
		return bAreaDamage ? EEFPDeath::Blown : EEFPDeath::Struck;
	}
	// An impact: what it was from.
	if (Now - LastContact.At < 0.15 && LastContact.Other.IsValid())
	{
		const UPrimitiveComponent* O = LastContact.Other.Get();
		const FVector Rel = LastContact.OtherVelocity - LastContact.MyVelocity; // cm/s
		// How fast they met: what is left of it after the solve, or what the impulse took out (2026-11-22: a 14 m/s
		// block into a grunt read 2.6 m/s afterwards, both moving on together, and the blow came out limp).
		const float Closing = FMath::Max((float)Rel.Size(), LastContact.ImpactSpeed);
		const bool bMoving = O->IsSimulatingPhysics() && Closing > 1.5 * EFP::M;
		const bool bFromAbove = LastContact.Point.Z > Mid.Z + 0.25 * HH && LastContact.OtherVelocity.Z < -0.5 * EFP::M;
		if (bMoving && bFromAbove)
		{
			OutPoint = LastContact.Point;
			OutDir = LastContact.OtherVelocity.GetSafeNormal();
			return EEFPDeath::Crushed;
		}
		if (bMoving && Closing > 3.0 * EFP::M)
		{
			OutPoint = LastContact.Point;
			OutDir = (Rel.SizeSquared() > 1.0 ? Rel : LastContact.OtherVelocity).GetSafeNormal();
			OutSpeed = FMath::Clamp(Closing / EFP::M * 0.7f, 3.f, T.RagdollLaunchSpeed);
			return EEFPDeath::Struck;
		}
	}
	OutPoint = Mid;
	OutDir = FVector::ZeroVector;
	return EEFPDeath::Limp;
}

// ---------------------------------------------------------------------------------------------------------------------
// Seeing it coming

AEFPTarget::FThreat AEFPTarget::FindThreat()
{
	FThreat Best;
	Best.TimeToHit = TNumericLimits<float>::Max();
	if (!Stage || !GetWorld()) return Best;
	const FEFPTuning& T = Tuning();
	const FVector Up = FVector::UpVector;
	const FVector Mid = Capsule->GetComponentLocation();
	const float HH = Capsule->GetScaledCapsuleHalfHeight(), R = Capsule->GetScaledCapsuleRadius();
	const FVector SegA = Mid - Up * (HH - R), SegB = Mid + Up * (HH - R);
	const FVector Mine = Capsule->IsSimulatingPhysics() ? Capsule->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	const FVector Gravity(0, 0, GetWorld()->GetGravityZ());

	// Will it reach the body within the lead, on its arc (or line)?
	auto Consider = [&](const FVector& P0, const FVector& V0, float Radius, bool bFalls)
	{
		const FVector V = V0 - Mine;
		if (V.Size() < T.BraceMinSpeed * EFP::M) return;
		for (float Tm = 0.f; Tm <= T.BraceLead + 1e-3f; Tm += 0.04f)
		{
			const FVector P = P0 + V * Tm + (bFalls ? Gravity * (0.5f * Tm * Tm) : FVector::ZeroVector);
			const FVector C = FMath::ClosestPointOnSegment(P, SegA, SegB);
			if ((P - C).Size() > R + Radius) continue;
			if (Tm < Best.TimeToHit)
			{
				// From above: coming down steeply as it arrives, or arriving over the head.
				const FVector Vc = V + (bFalls ? Gravity * Tm : FVector::ZeroVector);
				Best.bAny = true;
				Best.TimeToHit = Tm;
				Best.At = P0;
				Best.bOverhead = Vc.Z < -0.6 * Vc.Size() || P.Z > SegB.Z + R;
			}
			return;
		}
	};
	for (AEFPDamageableBody* B : Stage->GetBodies())
	{
		if (!B || B == this || B->IsBroken()) continue;
		UPrimitiveComponent* S = B->GetBody();
		if (!S || !S->IsSimulatingPhysics() || !S->RigidBodyIsAwake()) continue;
		const FVector E = S->Bounds.BoxExtent;
		Consider(S->Bounds.Origin, S->GetPhysicsLinearVelocity(), (float)(E.X + E.Y + E.Z) / 3.f, S->IsGravityEnabled());
	}
	// The trooper's kick, on its line.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Trooper.IsValid() && Now - TrooperLookupAt > 1.0)
	{
		TrooperLookupAt = Now;
		Trooper = Cast<AEFPPlayer>(UGameplayStatics::GetActorOfClass(this, AEFPPlayer::StaticClass()));
	}
	if (Trooper.IsValid())
		if (const UEFPKickComponent* K = Trooper->GetKick(); K && K->IsActive())
			Consider(K->GetCenter(), K->GetDirection() * (T.KickSpeed * EFP::M), Trooper->GetWeaponStats().KickRadius * EFP::M, false);
	return Best;
}

void AEFPTarget::UpdateBrace(float Dt)
{
	if (!Villain || !Villain->GetSkeletalMeshAsset()) return;
	UEFPVillainAnimInstance* Anim = GetVillainAnim();
	if (!Anim) return;
	const FEFPTuning& T = Tuning();
	const double Now = GetWorld()->GetTimeSeconds();
	const FThreat Th = FindThreat();
	if (Th.bAny)
	{
		if (ThreatSeenAt < 0.0) ThreatSeenAt = Now;
		ThreatLastAt = Now;
		ThreatAt = Th.At;
		if (Guard < 0.3f) bGuardOverhead = Th.bOverhead; // (the style is chosen as the guard goes up)
	}
	else if (Now - ThreatLastAt > 0.3)
	{
		ThreatSeenAt = -1.0;
	}
	// A moment to react (the eyes go first), then up; held while it is still coming (or just went by), then let go.
	const float Seen = ThreatSeenAt >= 0.0 ? (float)(Now - ThreatSeenAt) : -1.f;
	const float Reaction = FMath::Max(0.02f, T.BraceReaction + ReactionJitter);
	const bool bHold = Now - ThreatLastAt < T.BraceRelax * 0.5f;
	const bool bLook = (Seen >= 0.6f * Reaction) || (bHold && LookW > 0.f);
	const bool bGuard = (Seen >= Reaction) || (bHold && Guard > 0.f);
	Guard = bGuard ? FMath::Min(1.f, Guard + Dt / T.BraceRise) : FMath::Max(0.f, Guard - Dt / T.BraceRelax);
	LookW = bLook ? FMath::Min(1.f, LookW + Dt / T.BraceLookRise) : FMath::Max(0.f, LookW - Dt / T.BraceRelax);
	const bool bActive = Guard > 0.f || LookW > 0.f;
	if (bActive || Anim->GetInput().Guard > 0.f || Anim->GetInput().Look > 0.f)
		Anim->SetBrace(EaseOut(Guard), EaseOut(LookW), ThreatAt, bGuardOverhead);
	// (only seen ones animate; one bracing must, so its pose is right the moment it dies)
	Villain->VisibilityBasedAnimTickOption = bActive ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
		: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

// ---------------------------------------------------------------------------------------------------------------------
// Going down

void AEFPTarget::StartRagdoll(EEFPDeath How, const FVector& Was, const FVector& Point, const FVector& Dir, float Speed)
{
	const FEFPTuning& T = Tuning();
	const double Now = GetWorld()->GetTimeSeconds();
	Death = How;
	DiedAt = Now;
	VanishAt = Now + T.RagdollLifetime;
	bRagdoll = true;
	// Its pose at the blow: the brace it had up stays as the pose its muscles hold.
	UEFPVillainAnimInstance* Anim = GetVillainAnim();
	if (Anim) Anim->FreezeBrace();

	// The villain leaves its capsule as a ragdoll. It touches the ground and the copies of the blocks round it, like
	// debris otherwise - it never pushes the structure about.
	Villain->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Villain->SetCollisionObjectType(EFPCollision::Debris);
	Villain->SetCollisionResponseToAllChannels(ECR_Ignore);
	Villain->SetCollisionResponseToChannel(EFPCollision::Ground, ECR_Block);
	Villain->SetCollisionResponseToChannel(EFPCollision::Crusher, ECR_Block);
	Villain->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Villain->SetAllBodiesSimulatePhysics(true);
	Villain->SetSimulatePhysics(true);
	for (FBodyInstance* BI : Villain->Bodies)
		if (BI) BI->SetMaxDepenetrationVelocity(T.RagdollDepenetration * EFP::M); // caught inside a block: out gently
	Villain->WakeAllRigidBodies();
	Villain->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	const FVector Up = FVector::UpVector;
	FVector Dh = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
	if (Dh.IsNearlyZero()) Dh = Dir.GetSafeNormal();
	switch (How)
	{
	case EEFPDeath::Limp:
		// A fall: it goes on the way it was, slumping (2026-11-19: each used to be thrown the same way, +X).
		Villain->SetAllPhysicsLinearVelocity(Was);
		StartMuscles(T.MuscleStrength * T.LimpMuscle, NAME_None);
		break;
	case EEFPDeath::Crushed:
		// Pressed down under it, still holding up the guard it raised (the copies of the blocks push it down). One that
		// never saw it coming has no guard to hold: it folds nearly as limp.
		Villain->SetAllPhysicsLinearVelocity(Was);
		StartMuscles(T.MuscleStrength * FMath::Lerp(T.LimpMuscle, 1.f, Guard), NAME_None);
		break;
	case EEFPDeath::Struck:
	{
		// Thrown along the blow; the part it landed on goes first and furthest, and the body drives itself into the
		// struck pose (that part bent far back) while its muscles hold. The part by height up the body; its body the
		// rig's own bone for it (not a hood or a strap that happens to be nearer), a leg the nearer one.
		const float Feet = Capsule->GetComponentLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
		const float Frac = (float)(Point.Z - Feet) / FMath::Max(1.f, 2.f * Capsule->GetScaledCapsuleHalfHeight());
		StruckPart = Anim ? Anim->GetRig().PartAtHeight(Frac) : EEFPStruckPart::Chest;
		if (Anim && Anim->GetRig().bValid)
		{
			const FEFPVillainRig& Rig = Anim->GetRig();
			int32 Want = Rig.Spine[2];
			switch (StruckPart)
			{
			case EEFPStruckPart::Head: Want = Rig.Head; break;
			case EEFPStruckPart::Hips: Want = Rig.Pelvis; break;
			case EEFPStruckPart::Legs:
			{
				const FVector C0 = Villain->GetBoneLocation(Villain->GetBoneName(Rig.Calf[0]));
				const FVector C1 = Villain->GetBoneLocation(Villain->GetBoneName(Rig.Calf[1]));
				Want = FVector::DistSquared(C0, Point) <= FVector::DistSquared(C1, Point) ? Rig.Calf[0] : Rig.Calf[1];
				break;
			}
			default: break;
			}
			// the nearest bone up from it that has a body
			for (int32 B = Want; B != INDEX_NONE; B = Villain->GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(B))
				if (Villain->GetBodyInstance(Villain->GetBoneName(B))) { StruckBone = Villain->GetBoneName(B); break; }
		}
		if (Anim) Anim->SetStruck(1.f, StruckPart, Dh);
		// The blow lands on that part: it (and what hangs off it) takes the blow's full speed and the whip on top; the
		// rest of the body starts at StruckBodyShare of it and is dragged after - so the struck part leads, bent back.
		const float Share = StruckBone.IsNone() ? 1.f : T.StruckBodyShare;
		const FVector Lift = Up * (T.RagdollLaunchUp * Speed / T.RagdollLaunchSpeed);
		Villain->SetAllPhysicsLinearVelocity((Dh * Speed + Lift) * (Share * EFP::M));
		if (!StruckBone.IsNone())
		{
			const FVector Extra = Dh * (Speed * (1.f - Share) + T.StruckWhipSpeed) + Lift * (1.f - Share);
			Villain->ForEachBodyBelow(StruckBone, true, false, [&Extra](FBodyInstance* BI)
			{
				BI->SetLinearVelocity(Extra * EFP::M, true);
			});
		}
		const FVector Spin = FVector::CrossProduct(Up, Dh) * FMath::DegreesToRadians(T.RagdollSpinDeg);
		Villain->SetAllPhysicsAngularVelocityInRadians(Spin);
		StartMuscles(T.MuscleStrength, StruckBone);
		break;
	}
	case EEFPDeath::Blown:
	default:
		StruckPart = EEFPStruckPart::Chest;
		if (Anim) Anim->SetStruck(0.6f, StruckPart, Dh);
		Villain->SetAllPhysicsLinearVelocity((Dh * T.RagdollLaunchSpeed + Up * T.RagdollLaunchUp) * EFP::M);
		{
			const FVector Spin = FVector::CrossProduct(Up, Dh) * T.RagdollSpinDeg + FMath::VRand() * T.RagdollSpinDeg * 0.3f;
			Villain->SetAllPhysicsAngularVelocityInRadians(FVector(FMath::DegreesToRadians(Spin.X), FMath::DegreesToRadians(Spin.Y), FMath::DegreesToRadians(Spin.Z)));
		}
		StartMuscles(T.MuscleStrength * 0.6f, NAME_None);
		break;
	}
	MakeCrushers();
}

void AEFPTarget::StartMuscles(float Strength, FName LooseBone)
{
	// Each body is driven toward its animated pose relative to the body it hangs from (parent-space controls with the
	// skeletal animation as the target): muscle tone, not strings - gravity and blows still move it all. The struck
	// part's own joint stays loose, so the blow flings it back on the rest.
	UPhysicsAsset* PA = Villain ? Villain->GetPhysicsAsset() : nullptr;
	if (!PA || Strength <= 0.f) return;
	UPhysicsControlComponent* PC = NewObject<UPhysicsControlComponent>(this, TEXT("Muscles"));
	PC->RegisterComponent();
	PC->AddTickPrerequisiteComponent(Villain); // this frame's animated pose is the target
	FPhysicsControlData D;
	D.LinearStrength = 0.f;
	D.AngularStrength = Strength;
	D.AngularDampingRatio = 1.f;
	D.bUseSkeletalAnimation = true;
	D.bEnabled = true;
	MuscleNames.Reset();
	for (const TObjectPtr<USkeletalBodySetup>& Setup : PA->SkeletalBodySetups)
	{
		if (!Setup) continue;
		const FName Bone = Setup->BoneName;
		const FName Parent = UE::PhysicsControl::GetPhysicalParentBone(Villain, Bone);
		if (Parent.IsNone()) continue;
		FPhysicsControlData Di = D;
		if (!LooseBone.IsNone() && Bone == LooseBone) Di.AngularStrength = Strength * Tuning().StruckJointLoose;
		const FName Name = PC->CreateControl(Villain, Parent, Villain, Bone, Di, FPhysicsControlTarget(), MuscleSet);
		if (!Name.IsNone()) MuscleNames.Add(Name);
	}
	Muscles = PC;
	MuscleLevel = 1.f;
}

void AEFPTarget::TickDeath(float Dt)
{
	UpdateCrushers(Dt);
	if (!Muscles) return;
	// Held for MuscleHold, then let go over MuscleFade (eased: the last of it goes slowly).
	const FEFPTuning& T = Tuning();
	const float Age = (float)(GetWorld()->GetTimeSeconds() - DiedAt);
	const float Lin = Age <= T.MuscleHold ? 1.f : FMath::Clamp(1.f - (Age - T.MuscleHold) / FMath::Max(0.01f, T.MuscleFade), 0.f, 1.f);
	const float Level = Lin * Lin;
	if (Level <= 0.f)
	{
		MuscleLevel = 0.f;
		Muscles->DestroyControl(MuscleSet);
		Muscles->DestroyComponent();
		Muscles = nullptr;
		return;
	}
	if (FMath::IsNearlyEqual(Level, MuscleLevel, 1e-3f)) return;
	MuscleLevel = Level;
	FPhysicsControlMultiplier M;
	M.AngularStrengthMultiplier = Level;
	Muscles->SetControlMultipliersInSet(MuscleSet, M);
}

// ---------------------------------------------------------------------------------------------------------------------
// The blocks round the body

void AEFPTarget::MakeCrushers()
{
	if (!Stage || !Villain) return;
	const FEFPTuning& T = Tuning();
	const FVector Me = Villain->Bounds.Origin;
	const double Range = T.CrusherRange * EFP::M;
	for (AEFPDamageableBody* B : Stage->GetBodies())
	{
		if (CrusherBoxes.Num() >= 16) break;
		if (!B || B == this || B->IsBroken() || Cast<AEFPTarget>(B)) continue;
		UPrimitiveComponent* Src = B->GetBody();
		if (!Src || Src->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		if (FVector::Dist(Src->Bounds.Origin, Me) - Src->Bounds.SphereRadius > Range) continue;
		const FBoxSphereBounds Local = Src->CalcBounds(FTransform::Identity);
		UBoxComponent* Box = NewObject<UBoxComponent>(this);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetBoxExtent(Local.BoxExtent * Src->GetComponentScale().GetAbs(), false);
		Box->SetCollisionObjectType(EFPCollision::Crusher);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(EFPCollision::Debris, ECR_Block);
		Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->SetHiddenInGame(true);
		Box->SetWorldLocationAndRotation(Src->GetComponentTransform().TransformPosition(Local.Origin), Src->GetComponentQuat());
		Box->RegisterComponent();
		CrusherBoxes.Add(Box);
		CrusherSources.Add(B);
		CrusherCentres.Add(Local.Origin);
	}
}

void AEFPTarget::UpdateCrushers(float Dt)
{
	for (int32 I = 0; I < CrusherBoxes.Num(); I++)
	{
		UBoxComponent* Box = CrusherBoxes[I];
		if (!Box) continue;
		AEFPDamageableBody* Src = CrusherSources[I].Get();
		UPrimitiveComponent* S = Src && !Src->IsBroken() ? Src->GetBody() : nullptr;
		if (!S || bVanishing)
		{
			if (Box->GetCollisionEnabled() != ECollisionEnabled::NoCollision) Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			continue;
		}
		// Where the block will be at the end of the next step: moved there kinematically (not teleported), the box
		// pushes the body with the block's own speed.
		const FVector V = S->IsSimulatingPhysics() ? S->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		Box->SetWorldLocationAndRotation(S->GetComponentTransform().TransformPosition(CrusherCentres[I]) + V * Dt, S->GetComponentQuat());
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The vanish

void AEFPTarget::UpdateVanish()
{
	// Every death ends the same (the user, 11-19: vertex collapse): RagdollLifetime after it, the body is still where it
	// lies and pours into a point at its middle - a sphere grows from there and whatever it takes in is drawn to the
	// point, the part at its edge swirling in - and is gone. (Tools/Env/add_vertex_collapse.py puts Vefects'
	// MF_Vefects_Vertex_Collapse into the villains' materials; these are its parameters.)
	const FEFPTuning& T = Tuning();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bVanishing)
	{
		if (Now < VanishAt) return;
		bVanishing = true;
		VanishedAt = Now;
		if (Muscles) { Muscles->DestroyControl(MuscleSet); Muscles->DestroyComponent(); Muscles = nullptr; MuscleLevel = 0.f; }
		// It lies still while it goes (asleep, not kinematic: a kinematic body would snap back to its animated pose).
		Villain->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
		Villain->SetAllPhysicsAngularVelocityInRadians(FVector::ZeroVector);
		Villain->PutAllRigidBodiesToSleep();
		// The point a little under the middle of its bounds: the function swirls about the axis from the point to the
		// object's position, which a material sees as the middle of its bounds - the same point would make that axis
		// zero (NaN: the whole body vanished in one frame). Below it, the axis is upright: a spiral down into the point.
		CollapseCentre = Villain->Bounds.Origin - FVector(0, 0, FMath::Max(5.0, 0.15 * Villain->Bounds.SphereRadius));
		CollapseRadius = FMath::Max(30.f, (float)Villain->Bounds.SphereRadius * T.CollapseReach);
		CollapseMats.Reset();
		for (int32 I = 0; I < Villain->GetNumMaterials(); I++)
			if (UMaterialInstanceDynamic* M = Villain->CreateAndSetMaterialInstanceDynamic(I)) CollapseMats.Add(M);
		for (UMaterialInstanceDynamic* M : CollapseMats)
		{
			M->SetVectorParameterValue(TEXT("CollapsePos"), FLinearColor(CollapseCentre));
			M->SetScalarParameterValue(TEXT("CollapseHardness"), T.CollapseHardness);
			M->SetScalarParameterValue(TEXT("CollapseIntensity"), 1.f);
			M->SetVectorParameterValue(TEXT("CollapseEmColor"), T.CollapseGlowColor);
			M->SetScalarParameterValue(TEXT("CollapseEmIntensity"), T.CollapseGlow);
			M->SetScalarParameterValue(TEXT("Rotator 02"), T.CollapseSwirl);
			M->SetScalarParameterValue(TEXT("CollapseRadius"), 1.f);
		}
	}
	const float A = FMath::Clamp((float)(Now - VanishedAt) / FMath::Max(0.05f, T.CollapseTime), 0.f, 1.f);
	CollapseAmount = A;
	// slow to start, then it all goes: the sphere grows on an ease-in
	const float Radius = FMath::Max(1.f, CollapseRadius * FMath::Pow(A, 1.25f));
	for (UMaterialInstanceDynamic* M : CollapseMats)
		if (M) M->SetScalarParameterValue(TEXT("CollapseRadius"), Radius);
	if (A >= 1.f)
	{
		Villain->SetVisibility(false, true);
		Destroy();
	}
}
