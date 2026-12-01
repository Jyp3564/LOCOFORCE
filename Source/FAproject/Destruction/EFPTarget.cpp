#include "Destruction/EFPTarget.h"
#include "Core/EFPAssets.h"
#include "Stage/EFPStage.h"
#include "Stage/EFPStageData.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

AEFPTarget::AEFPTarget()
{
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	RootComponent = Capsule;
	Body = Capsule;
	EFPCollision::SetupDamageableBody(Capsule, EFPCollision::Target);
	Capsule->SetSimulatePhysics(true);
	Capsule->BodyInstance.bStartAwake = false;
	Capsule->BodyInstance.bUseCCD = true;
	Capsule->SetCapsuleSize(50.f, 80.f);

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Capsule);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetStaticMesh(EFPAssets::Sphere());
	Visual->SetCastShadow(false);

	Villain = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Villain"));
	Villain->SetupAttachment(Capsule);
	Villain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Its idle plus the brace and the struck pose, all from code (EFPVillainAnimInstance).
	Villain->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Villain->SetAnimInstanceClass(UEFPVillainAnimInstance::StaticClass());
	Villain->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

UEFPVillainAnimInstance* AEFPTarget::GetVillainAnim() const
{
	return Villain ? Cast<UEFPVillainAnimInstance>(Villain->GetAnimInstance()) : nullptr;
}

int32 AEFPTarget::VillainIndex(ETargetKind K)
{
	switch (K)
	{
	case ETargetKind::Armored: return 1;
	case ETargetKind::Exposed: return 2;
	case ETargetKind::Big: return 3;
	default: return 0;
	}
}

float AEFPTarget::SizeMultiplier(ETargetKind K)
{
	switch (K)
	{
	case ETargetKind::Big: return 1.7f;
	case ETargetKind::Armored: return 1.15f;
	default: return 1.f;
	}
}

void AEFPTarget::Init(ETargetKind InKind, float WeakPointRadiusM, int32 Variant)
{
	Kind = InKind;
	const FEFPTuning& T = Tuning();
	if (Kind == ETargetKind::WeakPoint)
	{
		// A capsule whose half height equals its radius is a sphere.
		const float R = WeakPointRadiusM * EFP::M;
		Capsule->SetCapsuleSize(R, R);
		Capsule->SetSimulatePhysics(false);
		Capsule->SetMobility(EComponentMobility::Movable);
		Visual->SetRelativeScale3D(FVector(WeakPointRadiusM * 2.f));
		Villain->SetVisibility(false);
		Villain->SetComponentTickEnabled(false);
		return;
	}
	// Unity capsule: radius 0.5 × size, height 1.6 × size.
	const float K = SizeMultiplier(Kind);
	Capsule->SetCapsuleSize(50.f * K, 80.f * K);
	// The villain stands in it, feet at its bottom, scaled from its own height to the capsule's, facing the way the
	// trooper comes in (the stage's front, -X). On the desert island (region 1, 2026-11-18) the crew is City of
	// Brass's cursed dead; elsewhere the Sci-Fi Troopers (~1.82 m, facing their +Y).
	const FEFPStageDef* Def = Stage ? Stage->GetStageDef() : nullptr;
	EFPAssets::FVillainLook Look;
	if (Def && Def->Region == 1) Look = EFPAssets::IslandVillain(Kind, Variant);
	if (!Look.Mesh) Look = EFPAssets::FVillainLook{ EFPAssets::VillainMesh(VillainIndex(Kind)), nullptr, 182.f, 90.f };
	if (Look.Mesh)
	{
		Villain->SetSkeletalMeshAsset(Look.Mesh);
		const float S = 160.f * K / FMath::Max(50.f, Look.HeightCm);
		Villain->SetRelativeLocationAndRotation(FVector(0, 0, -80.f * K), FRotator(0, Look.YawDeg, 0));
		VillainBaseRot = FRotator(0, Look.YawDeg, 0).Quaternion();
		Villain->SetRelativeScale3D(FVector(S));
		IdleAnim = Look.Idle;
		// It faces the capsule's -X; in its own space that is:
		VillainForwardCS = FRotator(0, -Look.YawDeg, 0).RotateVector(FVector(-1, 0, 0));
	}
	// The kind's badge over its head (exposed yellow, armoured grey, big red; grunts have none)
	Visual->SetRelativeLocation(FVector(0, 0, 80.f * K + 28.f));
	Visual->SetRelativeScale3D(FVector(0.22f));
	Visual->SetVisibility(Kind != ETargetKind::Grunt);
	const float Mass = Kind == ETargetKind::Big ? T.BigTargetMass
		: Kind == ETargetKind::Armored ? T.TargetMass * 2.f : T.TargetMass;
	Capsule->SetMassOverrideInKg(NAME_None, Mass, true);
	// A capsule on its side would otherwise roll across the ground forever.
	Capsule->SetAngularDamping(T.TargetAngularDamping);
}

void AEFPTarget::BeginPlay()
{
	FLinearColor C(0.25f, 0.55f, 0.25f); // grunt
	switch (Kind)
	{
	case ETargetKind::Armored: C = FLinearColor(0.55f, 0.6f, 0.68f); break;
	case ETargetKind::Big: C = FLinearColor(0.85f, 0.3f, 0.25f); break;
	case ETargetKind::Exposed: C = FLinearColor(1.f, 0.85f, 0.3f); break;
	case ETargetKind::WeakPoint: C = FLinearColor(1.f, 0.35f, 0.15f); break;
	default: break;
	}
	EFPAssets::Tint(Visual, C);
	if (Kind != ETargetKind::WeakPoint && Villain->GetSkeletalMeshAsset())
	{
		UAnimSequence* Idle = IdleAnim ? IdleAnim.Get() : EFPAssets::VillainAnim(VillainIndex(Kind), TEXT("Idle"));
		if (!GetVillainAnim()) Villain->InitAnim(true);
		if (UEFPVillainAnimInstance* Anim = GetVillainAnim())
			Anim->Setup(Idle, VillainForwardCS, Idle ? FMath::FRandRange(0.f, Idle->GetPlayLength()) : 0.f); // not all breathing in step
		ReactionJitter = FMath::FRandRange(-0.03f, 0.05f); // not all flinching in step either
	}
	// (The villains wear their own materials only: the glowing overlay they had from 2026-11-18 was taken off again on
	// 2026-11-19 at the user's word.)
	// Seen through whatever hides it: drawn into custom depth with its kind as the stencil, and the post-process
	// (M_EFP_HiddenTargets) stripes its silhouette in the kind's colour wherever something is in front of it.
	UPrimitiveComponent* Shown = Kind == ETargetKind::WeakPoint || !Villain->GetSkeletalMeshAsset()
		? static_cast<UPrimitiveComponent*>(Visual) : static_cast<UPrimitiveComponent*>(Villain);
	Shown->SetRenderCustomDepth(true);
	// a villain body is also a character to the anime look (a weak point's plain shape is not)
	Shown->SetCustomDepthStencilValue(HiddenStencil(Kind) | (Shown == Villain ? EFP::CharacterStencil : 0));
	Super::BeginPlay();
}

int32 AEFPTarget::HiddenStencil(ETargetKind K)
{
	switch (K)
	{
	case ETargetKind::Armored: return 2;
	case ETargetKind::Exposed: return 3;
	case ETargetKind::Big: return 4;
	case ETargetKind::WeakPoint: return 5;
	default: return 1;
	}
}

bool AEFPTarget::ShowsThroughWalls() const
{
	const UPrimitiveComponent* Shown = Kind == ETargetKind::WeakPoint || !Villain->GetSkeletalMeshAsset()
		? static_cast<const UPrimitiveComponent*>(Visual) : static_cast<const UPrimitiveComponent*>(Villain);
	return !bBroken && Shown->bRenderCustomDepth && (Shown->CustomDepthStencilValue & 15) == HiddenStencil(Kind);
}

FLinearColor AEFPTarget::GlowColor(ETargetKind K)
{
	switch (K)
	{
	case ETargetKind::Armored: return FLinearColor(0.75f, 0.88f, 1.f);
	case ETargetKind::Big: return FLinearColor(1.f, 0.18f, 0.1f);
	case ETargetKind::Exposed: return FLinearColor(1.f, 0.8f, 0.15f);
	case ETargetKind::WeakPoint: return FLinearColor(1.f, 0.35f, 0.15f);
	default: return FLinearColor(0.2f, 1.f, 0.55f);
	}
}

void AEFPTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bRagdoll) { TickDeath(DeltaSeconds); UpdateVanish(); return; }
	if (bBroken || Kind == ETargetKind::WeakPoint) return;
	// In the sea: a ring-out, whatever else (first: not a fall death, even when it got there at rest).
	if (GetActorLocation().Z < Tuning().RingOutHeight * EFP::M)
	{
		bRangOut = true;
		OnRingOut.Broadcast(this);
		Break(FVector::DownVector);
		return;
	}
	UpdateBrace(DeltaSeconds);
	UpdateRighting(DeltaSeconds);
	UpdateStagger(DeltaSeconds);
	SupportCheckIn -= DeltaSeconds;
	if (SupportCheckIn <= 0.f)
	{
		SupportCheckIn = 0.1f;
		CheckFooting();
		if (CheckFallDeath()) return;
	}
}

void AEFPTarget::UpdateStagger(float Dt)
{
	// A sudden change in its speed (a shove, a near blast, a short drop) is a jolt: the body leans the way it was thrown
	// and springs back up, a damped spring per horizontal axis. The capsule itself stays upright.
	if (!Villain || !Villain->GetSkeletalMeshAsset() || Dt <= 0.f) return;
	const FEFPTuning& T = Tuning();
	const FVector V = GetVelocityMS();
	const FVector Jolt = V - LastVelocityMS;
	LastVelocityMS = V;
	// Horizontal jolts lean it that way; landing from a drop (a jolt upward) bows it forward a little.
	FVector2D Push(Jolt.X, Jolt.Y);
	if (Jolt.Z > T.StaggerMinJolt) Push += FVector2D(GetActorForwardVector().X, GetActorForwardVector().Y) * (Jolt.Z * 0.35f);
	const float W = UE_TWO_PI * T.StaggerFrequency;
	if (Push.Size() >= T.StaggerMinJolt)
	{
		// (an undamped kick of rate r peaks near r / ω: so r = ω × the lean wanted)
		const float Lean = FMath::Min(Push.Size() * T.StaggerPerSpeed, T.StaggerMaxDeg);
		StaggerRate += Push.GetSafeNormal() * (Lean * W * 1.3f);
	}
	if (Stagger.IsNearlyZero(0.01f) && StaggerRate.IsNearlyZero(0.01f))
	{
		if (!Stagger.IsZero()) { Stagger = StaggerRate = FVector2D::ZeroVector; Villain->SetRelativeRotation(VillainBaseRot); }
		return;
	}
	// Semi-implicit Euler, a few sub-steps for a stiff spring at 50 Hz.
	constexpr int32 Sub = 4;
	const float H = Dt / Sub;
	for (int32 i = 0; i < Sub; i++)
	{
		StaggerRate += (-W * W * Stagger - 2.f * T.StaggerDamping * W * StaggerRate) * H;
		Stagger += StaggerRate * H;
	}
	if (Stagger.Size() > T.StaggerMaxDeg)
	{
		Stagger = Stagger.GetSafeNormal() * T.StaggerMaxDeg;
		StaggerRate *= 0.5f;
	}
	// Tip the body about its feet (its mesh's origin) towards the lean, in world terms, over the way it stands.
	const FVector2D Dir = Stagger.GetSafeNormal();
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, FVector(Dir.X, Dir.Y, 0.f)).GetSafeNormal();
	const FQuat Lean = Axis.IsNearlyZero() ? FQuat::Identity : FQuat(Axis, FMath::DegreesToRadians(Stagger.Size()));
	Villain->SetWorldRotation(Lean * (Capsule->GetComponentQuat() * VillainBaseRot));
}

void AEFPTarget::UpdateRighting(float Dt)
{
	// Tipped over and come to rest while still standing in the game (2026-11-19, the user): it gets back up, rolling
	// up about the lower end of its capsule, so it never lies about looking beaten while it isn't.
	if (!Capsule->IsSimulatingPhysics()) return;
	const FEFPTuning& T = Tuning();
	const float HH = Capsule->GetScaledCapsuleHalfHeight(), R = Capsule->GetScaledCapsuleRadius();
	if (RightingTime < 0.f)
	{
		const FVector Up = Capsule->GetUpVector();
		const float Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)Up.Z, -1.f, 1.f)));
		// At rest, and so is everything round it: a collapse plays out first (a big one getting up under a lintel still
		// coming down would walk out from under it), then whoever is still standing in the game gets up.
		const bool bAtRest = GetVelocityMS().Size() < T.RightAtRestSpeed && Capsule->GetPhysicsAngularVelocityInDegrees().Size() < 90.f
			&& (!Stage || Stage->AllBodiesSlow(T.SettleSpeed));
		TiltedFor = Tilt > T.RightAboveDeg && bAtRest ? TiltedFor + Dt : 0.f;
		if (TiltedFor < T.RightAfter) return;
		// upright, facing the way its body points along the ground (or the way it faced, if it stands nearly upright)
		const FVector Flat = FVector(Up.X, Up.Y, 0.f).GetSafeNormal();
		const float Yaw = Flat.IsNearlyZero() ? Capsule->GetComponentRotation().Yaw : Flat.Rotation().Yaw;
		const FQuat To = FRotator(0.f, Yaw, 0.f).Quaternion();
		const FVector Pivot = Capsule->GetComponentLocation() - Up * (HH - R); // the lower end's centre stays where it is
		// Not into something: pinned under a slab or against a wall, it stays down until there is room to stand.
		FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPRighting), false, this);
		if (GetWorld()->OverlapAnyTestByObjectType(Pivot + FVector(0, 0, HH - R + 8.0), To, EFPCollision::Solid(),
			FCollisionShape::MakeCapsule(R - 4.f, HH - 4.f), Q))
		{
			TiltedFor = 0.f;
			return;
		}
		RightingTime = 0.f;
		RightFrom = Capsule->GetComponentQuat();
		RightTo = To;
		RightPivot = Pivot;
	}
	RightingTime += Dt;
	const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(RightingTime / T.RightTime, 0.f, 1.f));
	const FQuat Q = FQuat::Slerp(RightFrom, RightTo, A);
	Capsule->SetWorldLocationAndRotation(RightPivot + Q.GetUpVector() * (HH - R), Q, false, nullptr, ETeleportType::TeleportPhysics);
	Capsule->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Capsule->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	LastVelocityMS = FVector::ZeroVector;
	if (A >= 1.f)
	{
		RightingTime = -1.f;
		TiltedFor = 0.f;
	}
}

void AEFPTarget::CheckFooting()
{
	// Targets start asleep so the stage stands still until it's hit; but a sleeping body isn't woken when what it
	// stands on is broken away, and it would stand on nothing. So: asleep, and nothing just under the feet -> fall.
	if (!Capsule->IsSimulatingPhysics() || Capsule->RigidBodyIsAwake()) return;
	const FVector Bottom = GetActorLocation() - FVector(0, 0, Capsule->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPFooting), false, this);
	FHitResult Hit;
	const double R = Capsule->GetScaledCapsuleRadius() * 0.5;
	for (const FVector& Off : { FVector::ZeroVector, FVector(R, 0, 0), FVector(-R, 0, 0), FVector(0, R, 0), FVector(0, -R, 0) })
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Bottom + Off + FVector(0, 0, 10), Bottom + Off - FVector(0, 0, 15), EFPCollision::Solid(), Q))
			return; // standing on something
	Capsule->WakeRigidBody();
}

AEFPDamageableBody* AEFPTarget::BodyUnderFeet() const
{
	const FBoxSphereBounds& B = Capsule->Bounds;
	const FVector Low(B.Origin.X, B.Origin.Y, B.Origin.Z - B.BoxExtent.Z);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPFloor), false, this);
	FHitResult Hit;
	const double R = Capsule->GetScaledCapsuleRadius() * 0.5;
	for (const FVector& Off : { FVector::ZeroVector, FVector(R, 0, 0), FVector(-R, 0, 0), FVector(0, R, 0), FVector(0, -R, 0) })
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Low + Off + FVector(0, 0, 10), Low + Off - FVector(0, 0, 25), EFPCollision::Solid(), Q))
			if (AEFPDamageableBody* D = Cast<AEFPDamageableBody>(Hit.GetActor()); D && !Cast<AEFPTarget>(D) && !D->IsBroken()) return D;
	return nullptr;
}

bool AEFPTarget::CheckFallDeath()
{
	if (!Capsule->IsSimulatingPhysics() || !Villain || !Villain->GetSkeletalMeshAsset()) return false;
	const FEFPTuning& T = Tuning();
	const double Drop = T.FallDeathDrop * EFP::M;
	const double Low = Capsule->Bounds.Origin.Z - Capsule->Bounds.BoxExtent.Z;
	if (!bFootingKnown)
	{
		// Where it stood and on what, as the stage stood still at the start.
		bFootingKnown = true;
		StandLowZ = Low;
		Floor = BodyUnderFeet();
		bHadFloor = Floor.IsValid();
		if (bHadFloor) FloorZ0 = Floor->GetBody()->Bounds.Origin.Z;
		return false;
	}
	// The floor broken: a cut leaves a piece under it (that is its floor now, from here); a blow leaves nothing.
	if (bHadFloor && !bFloorLost && (!Floor.IsValid() || Floor->IsBroken()))
	{
		if (AEFPDamageableBody* Piece = BodyUnderFeet()) { Floor = Piece; FloorZ0 = Piece->GetBody()->Bounds.Origin.Z; }
		else { Floor = nullptr; bFloorLost = true; }
	}
	// Still falling: not yet (and one that goes into the sea rings out instead).
	if (GetVelocityMS().Z < -T.FallDeathLandSpeed) return false;
	const bool bOwnFall = StandLowZ - Low >= Drop;
	const bool bFloorFell = Floor.IsValid() && FloorZ0 - Floor->GetBody()->Bounds.Origin.Z >= Drop;
	if (!bOwnFall && !bFloorFell && !bFloorLost) return false;
	bFellToDeath = true;
	Break(FVector::ZeroVector);
	return true;
}

float AEFPTarget::InitialDurability() const
{
	const FEFPTuning& T = Tuning();
	switch (Kind)
	{
	case ETargetKind::Big: return T.BigTargetDurability;
	case ETargetKind::WeakPoint: return T.WeakPointDurability;
	default: return T.TargetDurability;
	}
}

float AEFPTarget::ImpulseThreshold() const
{
	return Kind == ETargetKind::Big ? Tuning().BigTargetImpulseThreshold : Tuning().TargetImpulseThreshold;
}

bool AEFPTarget::HandleCountedBlow(float Amount, const FVector& Direction)
{
	if (Kind != ETargetKind::WeakPoint || (HitsToBreak <= 1 && !bCountsBlows) || bBroken) return false;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// Reeling from the last blow, or one too light to have broken it: nothing (no chipping either).
	if (Now < ShrugUntil || Amount + 1e-4f < MaxDurability) return true;
	if (++HitsTaken >= HitsToBreak)
	{
		Break(Direction);
		return true;
	}
	ShrugUntil = Now + WeakHitShrugTime;
	OnWeakHit.Broadcast(this);
	return true;
}

void AEFPTarget::SetOrbShown(bool bShown)
{
	if (Visual) Visual->SetVisibility(bShown);
}

float AEFPTarget::ReceiveKick(float Power, const FVector& Direction)
{
	if (bBroken) return Power;
	switch (Kind)
	{
	case ETargetKind::Armored:
		return 0.f; // the kick glances off the armour and stops
	case ETargetKind::Big:
		DirectHits++;
		if (DirectHits >= 2) Break(Direction);
		return 0.f; // too big to go through
	default:
	{
		if (HandleCountedBlow(Power, Direction))
			return bBroken ? FMath::Max(0.f, Power - MaxDurability) : 0.f; // (not broken: the kick stops on it)
		const float Left = Super::ReceiveKick(Power, Direction);
		if (bBroken && Kind == ETargetKind::Exposed) OnBonusKill.Broadcast(this);
		return Left;
	}
	}
}

void AEFPTarget::ApplyDamage(float Amount, const FVector& Direction)
{
	if (bBroken || Amount <= 0.f) return;
	if (HandleCountedBlow(Amount, Direction)) return;
	if (bAllowThrough) { Super::ApplyDamage(Amount, Direction); return; }
	switch (Kind)
	{
	case ETargetKind::Armored:
		return;
	case ETargetKind::Big:
		DirectHits++;
		if (DirectHits >= 2) Break(Direction);
		return;
	default:
		Super::ApplyDamage(Amount, Direction);
	}
}

void AEFPTarget::OnImpact(float Total, float AlreadyCounted)
{
	if (Kind == ETargetKind::WeakPoint) return;
	bAllowThrough = true;
	Super::OnImpact(Total, AlreadyCounted);
	bAllowThrough = false;
}

void AEFPTarget::ApplyAreaDamage(float Amount, const FVector& Direction, bool bBlast)
{
	// Armour shrugs off the kick's shockwave, not an explosion.
	if (Kind == ETargetKind::Armored && !bBlast) return;
	bAllowThrough = bAreaDamage = true;
	Super::ApplyAreaDamage(Amount, Direction, bBlast);
	bAllowThrough = bAreaDamage = false;
}

void AEFPTarget::OnBreak(const FVector& HitDirection)
{
	// Weak points and the drowned just go. A villain is knocked down where it is and fades out (it no longer counts:
	// it is broken, its collision is off).
	if (Kind == ETargetKind::WeakPoint || bRangOut || !Villain->GetSkeletalMeshAsset())
	{
		Destroy();
		return;
	}
	// The way it was going as it was beaten (its capsule's physics goes off next), and what beat it.
	const FVector Was = Capsule->IsSimulatingPhysics() ? Capsule->GetPhysicsLinearVelocity() : VelocityAtBreak * EFP::M;
	FVector Point, Dir;
	float Speed = 0.f;
	const EEFPDeath How = ClassifyDeath(HitDirection, Point, Dir, Speed);
	Capsule->SetSimulatePhysics(false);
	Visual->SetVisibility(false);
	Villain->SetRenderCustomDepth(false); // beaten: its silhouette through walls goes out, so the ones left stand out
	StartRagdoll(How, Was, Point, Dir, Speed);
}
