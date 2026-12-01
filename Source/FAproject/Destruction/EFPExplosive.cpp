#include "Destruction/EFPExplosive.h"
#include "Destruction/EFPAreaDamage.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

AEFPExplosive::AEFPExplosive()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Body = Mesh;
	Mesh->SetStaticMesh(EFPAssets::Cylinder());
	// The engine cylinder is already the drum: 1 m across, 1 m tall (centre 0.5 m above the ground).
	EFPCollision::SetupDamageableBody(Mesh, EFPCollision::Explosive);
	Mesh->SetSimulatePhysics(true);
	Mesh->BodyInstance.bStartAwake = false;
	Mesh->BodyInstance.bUseCCD = true;
	// Straight on the body instance: SetMassOverrideInKg would query physics materials during CDO construction.
	Mesh->BodyInstance.SetMassOverride(FEFPTuning::Get().ExplosiveMass, true);
}

void AEFPExplosive::BeginPlay()
{
	// A red fuel drum, the thing to set off (2026-11-18): dark rolling rims top and bottom, a yellow hazard band round
	// the middle and a bung on the lid. Trim only: no collision, gone with the drum.
	EFPAssets::Tint(Mesh, FLinearColor(0.6f, 0.04f, 0.025f));
	const FLinearColor Rim(0.05f, 0.05f, 0.055f), Band(0.78f, 0.47f, 0.1f); // (the posts' tape yellow, EFPBlock::AddKeyBand)
	auto Ring = [this](const FVector& At, double Diameter, double Height, const FLinearColor& Color) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(EFPAssets::Cylinder());
		C->SetupAttachment(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetRelativeLocation(At);
		C->SetRelativeScale3D(FVector(Diameter, Diameter, Height) / 100.0);
		C->RegisterComponent();
		EFPAssets::Tint(C, Color);
		return C;
	};
	// (the engine cylinder is the drum itself: 100 cm across and tall, pivot in the middle)
	for (double Z : { -46.0, 46.0 }) Ring(FVector(0, 0, Z), 104.0, 7.0, Rim);
	for (double Z : { -20.0, 20.0 }) Ring(FVector(0, 0, Z), 102.0, 4.0, Rim);
	// The band glows faintly, and pulses bright while the aim is on the drum.
	AddAimGlow(Ring(FVector::ZeroVector, 101.5, 24.0, Band), FLinearColor(1.f, 0.7f, 0.1f));
	Ring(FVector(24.0, 0, 51.0), 14.0, 4.0, Rim);
	Super::BeginPlay();
}

float AEFPExplosive::ImpulseThreshold() const
{
	return Tuning().ExplosiveImpulseTrigger;
}

void AEFPExplosive::OnImpact(float Total, float AlreadyCounted)
{
	if (Total > Tuning().ExplosiveImpulseTrigger) Fuse();
}

void AEFPExplosive::ApplyDamage(float Amount, const FVector& Direction)
{
	if (Amount > 0.f) Fuse();
}

float AEFPExplosive::ReceiveKick(float Power, const FVector& Direction)
{
	if (bBroken) return Power;
	Fuse();
	return FMath::Max(0.f, Power - Tuning().ExplosiveKickCost);
}

void AEFPExplosive::Fuse()
{
	if (bFused || bBroken) return;
	bFused = true;
	if (!HasActorBegunPlay()) { Detonate(); return; }
	GetWorldTimerManager().SetTimer(FuseTimer, this, &AEFPExplosive::Detonate, Tuning().ExplosiveDelay, false);
}

void AEFPExplosive::Detonate()
{
	if (bBroken) return;
	const FVector Center = GetActorLocation();
	const FEFPTuning& T = Tuning();
	OnExploded.Broadcast(this);
	Break(FVector::ZeroVector);
	EFPAreaDamage::Apply(GetWorld(), Center, T.ExplosiveRadius, T.ExplosiveCenterDamage, T.ExplosiveImpulse, this, true);
	Destroy();
}

void AEFPExplosive::OnBreak(const FVector& HitDirection)
{
	Mesh->SetVisibility(false, true);
}
