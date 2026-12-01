#include "Player/EFPKatanaComponent.h"
#include "Destruction/EFPBodySlicer.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPBoss.h"
#include "Destruction/EFPDamageableBody.h"
#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPTarget.h"
#include "Core/ConvexSlicer.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Core/EFPWeaponStats.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"

namespace
{
	AEFPDamageableBody* BodyOf(const UPrimitiveComponent* C)
	{
		return C ? Cast<AEFPDamageableBody>(C->GetOwner()) : nullptr;
	}

	int32 CutCost(const AEFPDamageableBody* B)
	{
		const AEFPBlock* K = Cast<AEFPBlock>(B);
		return K ? FMath::Max(1, FEFPMaterialSpec::Get(K->GetMaterialKind()).CutCost) : 1;
	}
}

// ----- The charge -----

float UEFPKatanaComponent::GetChargeRangeM() const
{
	const FEFPTuning& T = FEFPTuning::Get();
	return T.KatanaPreviewRange;
}

void UEFPKatanaComponent::BeginCharge(const FVector& From, const FVector& Dir)
{
	bCharging = true;
	bActive = false;
	Center = From;
	Direction = Dir.GetSafeNormal();
	ChargeElapsed = 0.f;
	ChargeDistance = 0.f;
}

EEFPChargeStep UEFPKatanaComponent::StepCharge(float Dt)
{
	if (!bCharging) return EEFPChargeStep::Moving;
	const FEFPTuning& T = FEFPTuning::Get();
	ChargeElapsed += Dt;
	const double Travel = T.KatanaChargeSpeed * EFP::M * Dt;
	// No cut of its own (the user, 11-18: only the second click cuts): it runs on until it meets something - then it
	// stops against it - or its time is up.
	FHitResult Hit;
	if (GetWorld()->SweepSingleByObjectType(Hit, Center, Center + Direction * Travel, FQuat::Identity, EFPCollision::Solid(),
		FCollisionShape::MakeSphere(T.KatanaProbeRadius * EFP::M)))
	{
		const double Move = FMath::Max(0.0, Hit.Distance);
		Center += Direction * Move;
		ChargeDistance += Move / EFP::M;
		ContactComponent = Hit.GetComponent();
		return EEFPChargeStep::Contact;
	}
	Center += Direction * Travel;
	ChargeDistance += Travel / EFP::M;
	return EEFPChargeStep::Moving;
}

// ----- The slash -----

bool UEFPKatanaComponent::Probe(const FVector& From, const FVector& Dir, FHitResult& OutHit, float RangeM) const
{
	const FEFPTuning& T = FEFPTuning::Get();
	const double Range = (RangeM > 0.f ? RangeM : T.KatanaRange) * EFP::M;
	if (!GetWorld()->SweepSingleByObjectType(OutHit, From, From + Dir.GetSafeNormal() * Range, FQuat::Identity,
		EFPCollision::Solid(), FCollisionShape::MakeSphere(T.KatanaProbeRadius * EFP::M)))
		return false;
	return BodyOf(OutHit.GetComponent()) != nullptr;
}

void UEFPKatanaComponent::Begin(const FVector& From, const FVector& Dir, EGaugeGrade Grade)
{
	const FEFPTuning& T = FEFPTuning::Get();
	bCharging = false;
	bActive = true;
	Elapsed = 0.f;
	Center = From;
	Direction = Dir.GetSafeNormal();
	BodiesCut = OthersHit = 0;
	BudgetTotal = FEFPWeaponStats::Of(GetOwner()).KatanaBudget(Grade);
	BudgetSpent = 0;
	LastPieces.Reset();
	FHitResult Hit;
	bWhiffed = !Probe(From, Direction, Hit);
	// Cutting the air: the line half a blade-length out (where a cut would meet whatever stood in front).
	SlashCentre = From + Direction * (FEFPWeaponStats::Of(GetOwner()).KatanaBladeLength * 0.5 * EFP::M);
	if (bWhiffed) return;
	SlashCentre = From + Direction * ((Hit.ImpactPoint - From) | Direction);
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(Direction, T.KatanaCutAngle, Sweep, Normal);
	Cut(From, Hit.ImpactPoint, Normal, FEFPWeaponStats::Of(GetOwner()).KatanaBudget(Grade));
}

void UEFPKatanaComponent::Cut(const FVector& From, const FVector& Contact, const FVector& Normal, int32 Budget)
{
	const FEFPTuning& T = FEFPTuning::Get();
	UWorld* World = GetWorld();
	// The plane runs through the aim line itself; the contact lies on it up to the probe radius - project it back.
	const FVector OnLine = From + Direction * ((Contact - From) | Direction);
	const double Depth = FEFPWeaponStats::Of(GetOwner()).KatanaCutDepth * EFP::M, Pad = 0.25 * EFP::M;
	const FVector BoxCentre = OnLine + Direction * (Depth * 0.5 - Pad);
	// Box axes: X along the aim, Y along the sweep, Z the cut's normal (2 cm either side).
	const FQuat BoxRot = FRotationMatrix::MakeFromXZ(Direction, Normal).ToQuat();
	const FVector Half(Depth * 0.5 + Pad, FEFPWeaponStats::Of(GetOwner()).KatanaBladeLength * 0.5 * EFP::M, 2.0);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, BoxCentre, BoxRot, EFPCollision::Solid(), FCollisionShape::MakeBox(Half));

	struct FFound { AEFPDamageableBody* Body; double Dist; };
	TArray<FFound> Found;
	TSet<AEFPDamageableBody*> Seen;
	for (const FOverlapResult& O : Overlaps)
	{
		AEFPDamageableBody* B = BodyOf(O.GetComponent());
		if (!B || B->IsBroken() || Seen.Contains(B)) continue;
		Seen.Add(B);
		FVector Closest = B->GetActorLocation();
		O.GetComponent()->GetClosestPointOnCollision(From, Closest);
		Found.Add({ B, (Closest - From) | Direction });
	}
	Found.Sort([](const FFound& A, const FFound& B) { return A.Dist < B.Dist; });

	const FEFPPlane Plane(Normal, OnLine);
	for (const FFound& F : Found)
	{
		if (!IsValid(F.Body) || F.Body->IsBroken()) continue;
		if (F.Body->IsA<AEFPTarget>() || F.Body->IsA<AEFPExplosive>())
		{
			// Targets and barrels don't stop the blade (armour shrugs it off, a big one takes it as a direct hit).
			F.Body->ApplyDamage(1e6f, Normal);
			OthersHit++;
			continue;
		}
		if (!EFPBodySlicer::CanSlice(F.Body))
		{
			// A boss's club stops the blade (what is behind it is not reached) - and the weapon takes the cut.
			if (const AEFPBlock* K = Cast<AEFPBlock>(F.Body); K && K->IsGuard())
			{
				if (AEFPBossClub* Club = Cast<AEFPBossClub>(F.Body)) { Club->StruckByBlade(Normal); OthersHit++; }
				break;
			}
			continue;
		}
		const int32 Cost = CutCost(F.Body);
		if (Cost > Budget) break; // the blade stops in the first block it can't get through
		TArray<AEFPBlockPiece*> Parts;
		if (!EFPBodySlicer::Slice(F.Body, Plane, T.KatanaGlowTime, T.KatanaSlipTime, Parts)) continue;
		Budget -= Cost;
		BudgetSpent += Cost;
		BodiesCut++;
		for (AEFPBlockPiece* P : Parts) LastPieces.Add(P);
	}

	if (BodiesCut + OthersHit == 0) { bWhiffed = true; return; }

	// The part above a slanted cut gets a nudge down the cut face so it starts sliding at once.
	FVector Downhill = FVector::VectorPlaneProject(-FVector::UpVector, Normal);
	if (Downhill.SizeSquared() > 1e-4)
	{
		Downhill.Normalize();
		const FVector UpSide = (Normal | FVector::UpVector) >= 0.0 ? Normal : -Normal;
		for (AEFPBlockPiece* P : LastPieces)
		{
			if (!IsValid(P) || !P->GetBody()) continue;
			if (((P->GetActorLocation() - OnLine) | UpSide) <= 0.0) continue;
			P->GetBody()->SetPhysicsLinearVelocity(P->GetBody()->GetPhysicsLinearVelocity()
				+ (Downhill * T.KatanaSlideSpeed + UpSide * 0.2f) * EFP::M);
		}
	}
	WakeAround(OnLine + Direction * (Depth * 0.5), FMath::Max(FEFPWeaponStats::Of(GetOwner()).KatanaBladeLength, FEFPWeaponStats::Of(GetOwner()).KatanaCutDepth));
	// (The shake comes with the swing's look, when the trooper lets the cut go: AEFPPlayer::ReleaseCut.)
	if (UEFPTimeSubsystem* Time = UEFPTimeSubsystem::Get(this))
		Time->Hitstop(T.KatanaHitstop, T.HitstopTimeScale);
}

void UEFPKatanaComponent::WakeAround(const FVector& At, float RadiusM)
{
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, EFPCollision::Damageable(), FCollisionShape::MakeSphere(RadiusM * EFP::M));
	for (const FOverlapResult& O : Overlaps)
		if (UPrimitiveComponent* C = O.GetComponent())
			if (C->IsSimulatingPhysics()) C->WakeRigidBody();
}

bool UEFPKatanaComponent::Step(float Dt)
{
	if (!bActive) return false;
	const FEFPTuning& T = FEFPTuning::Get();
	Elapsed += Dt;
	const double Travel = T.KatanaDashSpeed * EFP::M * Dt;
	FHitResult Hit;
	if (GetWorld()->SweepSingleByObjectType(Hit, Center, Center + Direction * Travel, FQuat::Identity, EFPCollision::Solid(),
		FCollisionShape::MakeSphere(T.BodyRadius * EFP::M)))
	{
		Center += Direction * Hit.Distance;
		bActive = false;
		return true;
	}
	Center += Direction * Travel;
	if (Elapsed >= T.KatanaDashTime) { bActive = false; return true; }
	return false;
}

float UEFPKatanaComponent::GetProgress() const
{
	return FMath::Clamp(Elapsed / FMath::Max(0.01f, FEFPTuning::Get().KatanaDashTime), 0.f, 1.f);
}

void UEFPKatanaComponent::Cancel()
{
	bActive = false;
	bCharging = false;
}

bool UEFPKatanaComponent::Preview(const FVector& From, const FVector& Dir, FVector& OutA, FVector& OutB, float RangeM, AActor** OutActor) const
{
	const FEFPTuning& T = FEFPTuning::Get();
	FHitResult Hit;
	if (OutActor) *OutActor = nullptr;
	if (!Probe(From, Dir, Hit, RangeM > 0.f ? RangeM : GetChargeRangeM())) return false;
	if (OutActor) *OutActor = Hit.GetActor();
	FVector Sweep, Normal;
	EFPKatanaMath::BladeAxes(Dir, T.KatanaCutAngle, Sweep, Normal);
	// Lay the line on the surface: probe along the aim at points spread over the blade.
	constexpr int32 Samples = 17;
	bool bAny = false;
	FCollisionObjectQueryParams Solid = EFPCollision::Solid();
	for (int32 i = 0; i < Samples; i++)
	{
		const double S = ((double)i / (Samples - 1) - 0.5) * FEFPWeaponStats::Of(GetOwner()).KatanaBladeLength * EFP::M;
		const FVector O = Hit.ImpactPoint + Sweep * S - Dir * (3.0 * EFP::M);
		FHitResult H;
		if (!GetWorld()->LineTraceSingleByObjectType(H, O, O + Dir * ((3.0 + FEFPWeaponStats::Of(GetOwner()).KatanaCutDepth) * EFP::M), Solid)) continue;
		const FVector P = H.ImpactPoint - Dir * 4.0;
		if (!bAny) OutA = P;
		OutB = P;
		bAny = true;
	}
	return bAny && !OutA.Equals(OutB, 1.0);
}
