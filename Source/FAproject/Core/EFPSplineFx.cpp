#include "Core/EFPSplineFx.h"
#include "Components/SplineComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"

AEFPSplineFx::AEFPSplineFx()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the train and the trooper have moved (they move in PrePhysics / DuringPhysics).
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
	Spline->SetMobility(EComponentMobility::Movable);
	Spline->bDrawDebug = false;

	Fx = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Fx"));
	Fx->SetupAttachment(Spline);
	Fx->SetAutoActivate(false);
}

UNiagaraSystem* AEFPSplineFx::PackSystem(const TCHAR* Name)
{
	return LoadObject<UNiagaraSystem>(nullptr, *FString::Printf(TEXT("/Game/SplineEffect2/Niagara/%s.%s"), Name, Name));
}

AEFPSplineFx* AEFPSplineFx::Spawn(UWorld* World, USceneComponent* InParent, const FTransform& InRelative, UNiagaraSystem* System,
	const TArray<FVector>& LocalPoints, bool bClosedLoop, float Speed, bool bStartOn)
{
	if (!World) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEFPSplineFx* A = World->SpawnActor<AEFPSplineFx>(P);
	if (!A) return nullptr;
	A->Follow(InParent, InRelative);
	A->Setup(System, LocalPoints, bClosedLoop, Speed);
	A->SetOn(bStartOn);
	return A;
}

void AEFPSplineFx::Setup(UNiagaraSystem* System, const TArray<FVector>& LocalPoints, bool bClosedLoop, float Speed)
{
	Spline->SetSplinePoints(LocalPoints, ESplineCoordinateSpace::Local, false);
	Spline->SetClosedLoop(bClosedLoop, false);
	Spline->UpdateSpline();
	if (System) Fx->SetAsset(System);
	SetSpeed(Speed);
}

void AEFPSplineFx::SetSpeed(float Speed)
{
	Fx->SetVariableFloat(TEXT("Speed"), Speed);
}

void AEFPSplineFx::Follow(USceneComponent* InParent, const FTransform& InRelative)
{
	Parent = InParent;
	Relative = InRelative;
	SnapToParent();
}

void AEFPSplineFx::SetOn(bool bInOn)
{
	if (bOn == bInOn) return;
	bOn = bInOn;
	if (bOn)
	{
		SnapToParent();
		Fx->Activate(true);
	}
	else
	{
		Fx->Deactivate();
	}
}

void AEFPSplineFx::SnapToParent()
{
	USceneComponent* P = Parent.Get();
	if (!P) return;
	const FTransform To = Relative * P->GetComponentTransform();
	if (To.Equals(GetActorTransform(), 0.01)) return;
	SetActorTransform(To, false, nullptr, ETeleportType::TeleportPhysics);
	// The pack's emitters run on the GPU, and the spline data interface only sends the spline's transform to the GPU
	// when the spline's shape version changes (NiagaraDataInterfaceSpline.cpp, PerInstanceTick: bSyncedGPUCopy).
	// Moving it is not enough: bump the version so the effect follows.
	Spline->UpdateSpline();
}

void AEFPSplineFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Parent.IsValid())
	{
		// The owner is gone: let the effect finish and go.
		if (bOn) SetOn(false);
		if (!Fx->IsActive()) Destroy();
		return;
	}
	SnapToParent();
}
