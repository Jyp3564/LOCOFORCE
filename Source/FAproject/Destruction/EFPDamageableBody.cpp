#include "Destruction/EFPDamageableBody.h"
#include "Core/DamageMath.h"
#include "Core/EFPTuning.h"
#include "Core/EFPCollision.h"
#include "Components/PrimitiveComponent.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"

DEFINE_LOG_CATEGORY_STATIC(LogEFPImpact, Log, All);

AEFPDamageableBody::AEFPDamageableBody()
{
	PrimaryActorTick.bCanEverTick = true;
	// Run after physics so this frame's hit callbacks are in.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

const FEFPTuning& AEFPDamageableBody::Tuning() const
{
	return FEFPTuning::Get();
}

void AEFPDamageableBody::BeginPlay()
{
	Super::BeginPlay();
	MaxDurability = Durability = InitialDurability();
	ArmedAt = GetWorld()->GetTimeSeconds() + Tuning().DamageGracePeriod;
	if (Body)
	{
		Body->SetNotifyRigidBodyCollision(true);
		Body->OnComponentHit.AddDynamic(this, &AEFPDamageableBody::HandleHit);
		if (Body->IsSimulatingPhysics()) Body->PutRigidBodyToSleep();
	}
}

void AEFPDamageableBody::DelayArming(float Seconds)
{
	if (const UWorld* W = GetWorld()) ArmedAt = FMath::Max(ArmedAt, W->GetTimeSeconds() + Seconds);
}

bool AEFPDamageableBody::IsArmed() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() >= ArmedAt;
}

FVector AEFPDamageableBody::GetVelocityMS() const
{
	if (bBroken) return VelocityAtBreak; // (its physics is off by then: what it had as it broke)
	return Body && Body->IsSimulatingPhysics() ? Body->GetPhysicsLinearVelocity() / EFP::M : FVector::ZeroVector;
}

void AEFPDamageableBody::HandleHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	if (bBroken) return;
	NoteContact(OtherComp, Hit, NormalImpulse);
	StepImpulse += NormalImpulse.Size() / EFP::M; // kg·cm/s -> N·s
	FVector Other = FVector::ZeroVector;
	if (OtherComp && OtherComp->IsSimulatingPhysics()) Other = OtherComp->GetPhysicsLinearVelocity();
	const FVector Mine = Body && Body->IsSimulatingPhysics() ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	// Closing speed along the contact normal only (2026-11-19): something sliding across a body is no hit. A stone
	// floor woken under its load reports that load at once, and a grunt the kick shoved across it at 10 m/s made it a
	// "hit" that broke the floor (v2 2-4's line kick). With no normal, the whole relative speed, as before.
	const FVector Rel = Mine - Other;
	const FVector N = (NormalImpulse.IsNearlyZero() ? FVector(Hit.ImpactNormal) : NormalImpulse).GetSafeNormal();
	const double Closing = N.IsNearlyZero() ? Rel.Size() : FMath::Abs(FVector::DotProduct(Rel, N));
	StepClosingSpeed = FMath::Max(StepClosingSpeed, (float)(Closing / EFP::M));
}

void AEFPDamageableBody::MarkAimed()
{
	if (UWorld* W = GetWorld()) AimedAt = W->GetRealTimeSeconds();
}

bool AEFPDamageableBody::IsAimed() const
{
	return GetWorld() && GetWorld()->GetRealTimeSeconds() - AimedAt < 0.12;
}

void AEFPDamageableBody::AddAimGlow(UMeshComponent* Comp, const FLinearColor& Color)
{
	static TWeakObjectPtr<UMaterialInterface> GlowMat;
	if (!GlowMat.IsValid()) GlowMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/EFP/Materials/M_EFP_TargetGlow.M_EFP_TargetGlow"));
	if (!Comp || !GlowMat.IsValid()) return;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(GlowMat.Get(), this);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	Comp->SetOverlayMaterial(M);
	AimGlows.Add(M);
	AimLevel = -1.f; // set the look on the next tick
}

void AEFPDamageableBody::UpdateAimGlow(float Dt)
{
	// Faint all the time (a band reads as "here"), bright and quick-pulsing while the aim is on it.
	const float Want = IsAimed() ? 1.f : 0.f;
	const float Was = AimLevel;
	AimLevel = Was < 0.f ? Want : FMath::FInterpConstantTo(Was, Want, Dt, 8.f);
	if (Was == AimLevel) return;
	for (UMaterialInstanceDynamic* M : AimGlows)
	{
		if (!M) continue;
		M->SetScalarParameterValue(TEXT("Intensity"), FMath::Lerp(1.2f, 9.f, AimLevel));
		M->SetScalarParameterValue(TEXT("Body"), FMath::Lerp(0.08f, 0.7f, AimLevel));
		M->SetScalarParameterValue(TEXT("PulseSpeed"), FMath::Lerp(0.45f, 3.f, AimLevel));
	}
}

void AEFPDamageableBody::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bBroken) return;
	if (AimGlows.Num() > 0) UpdateAimGlow(DeltaSeconds);

	const FEFPTuning& T = Tuning();
	const float S = StepImpulse;
	StepImpulse = 0.f;
	const FVector V = GetVelocityMS();
	// Something must actually be moving for a rise in contact force to be a hit: a body woken under a load it was
	// already carrying (posts under a floor) suddenly reports that load, and must not take it as damage.
	const float Jolt = FMath::Max(StepClosingSpeed, (float)(V - LastVelocity).Size());
	LastVelocity = V;
	StepClosingSpeed = 0.f;

	const double Now = GetWorld()->GetTimeSeconds();
	if (bDebugImpacts && (S > 0.01f || bInEvent))
		UE_LOG(LogEFPImpact, Log, TEXT("[Impact] %s t=%.2f step=%.1f base=%.1f event=%d sum=%.1f"),
			*GetName(), Now, S, Baseline, bInEvent ? 1 : 0, EventSum);

	if (!bInEvent)
	{
		if (S > Baseline + T.ImpactStartEpsilon && Jolt >= T.ImpactMinSpeed)
		{
			bInEvent = true;
			// The event spans ImpactWindowSteps physics steps of the Unity build (0.02 s each, game time).
			EventEndsAt = Now + (T.ImpactWindowSteps - 1) * T.BaseFixedTimestep - 1e-4;
			EventSum = S - Baseline;
			EventApplied = 0.f;
			ApplyEvent();
			if (Now >= EventEndsAt) { bInEvent = false; Baseline = S; }
		}
		else
		{
			Baseline = S;
		}
	}
	else
	{
		EventSum += FMath::Max(0.f, S - Baseline);
		ApplyEvent();
		if (Now >= EventEndsAt) { bInEvent = false; Baseline = S; }
	}
}

void AEFPDamageableBody::ApplyEvent()
{
	if (EventSum <= EventApplied) return;
	if (!bBroken && IsArmed()) OnImpact(EventSum, EventApplied);
	EventApplied = EventSum;
}

void AEFPDamageableBody::OnImpact(float Total, float AlreadyCounted)
{
	const FEFPTuning& T = Tuning();
	const float Damage = EFPDamageMath::CollisionDamage(Total, ImpulseThreshold(), T.CollisionDamageScale)
		- EFPDamageMath::CollisionDamage(AlreadyCounted, ImpulseThreshold(), T.CollisionDamageScale);
	if (Damage > 0.f) ApplyDamage(Damage, FVector::ZeroVector);
}

void AEFPDamageableBody::ApplyDamage(float Amount, const FVector& Direction)
{
	if (bBroken || Amount <= 0.f) return;
	Durability -= Amount;
	if (Durability <= 0.0001f) Break(Direction);
}

float AEFPDamageableBody::ReceiveKick(float Power, const FVector& Direction)
{
	if (bBroken) return Power;
	const EFPDamageMath::FKickHit R = EFPDamageMath::ResolveKick(Power, Durability);
	if (R.bDestroyed) Break(Direction);
	else Durability -= R.DamageDealt;
	return R.PowerLeft;
}

void AEFPDamageableBody::WakeNeighbours()
{
	// Stage bodies start asleep, and a sleeping body isn't woken when what holds it up is taken away (PhysX, and so
	// the Unity build, did that): a bridge whose piers were kicked out hung in the air. Whatever touches this body as
	// it breaks wakes up and goes on under gravity (2026-11-18).
	UPrimitiveComponent* B = GetBody();
	UWorld* World = GetWorld();
	if (!B || !World || B->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return;
	const FBox Box = B->Bounds.GetBox().ExpandBy(WakeMarginCm);
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(EFPWakeNeighbours), false, this);
	World->OverlapMultiByObjectType(Hits, Box.GetCenter(), FQuat::Identity, EFPCollision::Damageable(),
		FCollisionShape::MakeBox(Box.GetExtent()), Q);
	for (const FOverlapResult& O : Hits)
		if (UPrimitiveComponent* C = O.GetComponent(); C && C->IsSimulatingPhysics() && !C->RigidBodyIsAwake()) C->WakeRigidBody();
}

void AEFPDamageableBody::Break(const FVector& Direction)
{
	if (bBroken) return;
	WakeNeighbours();
	VelocityAtBreak = GetVelocityMS();
	bBroken = true;
	Durability = 0.f;
	TInlineComponentArray<UPrimitiveComponent*> Prims(this);
	for (UPrimitiveComponent* P : Prims)
	{
		// Off the physics first: a simulating body with no collision is an invalid setup (warned every break)
		if (P->IsSimulatingPhysics()) P->SetSimulatePhysics(false);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	OnBreak(Direction);
	OnBroken.Broadcast(this);
}
