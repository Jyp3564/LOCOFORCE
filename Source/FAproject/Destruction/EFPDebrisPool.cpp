#include "Destruction/EFPDebrisPool.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "Core/EFPTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

AEFPDebrisPool::AEFPDebrisPool()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

int32 AEFPDebrisPool::Take()
{
	if (Free.Num() > 0) return Free.Pop(EAllowShrinking::No);
	if (All.Num() < FEFPTuning::Get().DebrisMax)
	{
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
		M->SetStaticMesh(EFPAssets::Cube());
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetCollisionObjectType(EFPCollision::Debris);
		M->SetCollisionResponseToAllChannels(ECR_Ignore);
		M->SetCollisionResponseToChannel(EFPCollision::Ground, ECR_Block);
		M->SetMobility(EComponentMobility::Movable);
		M->SetupAttachment(RootComponent);
		M->RegisterComponent();
		M->SetAbsolute(true, true, true);
		FChunk C;
		C.Mesh = M;
		C.MID = EFPAssets::Tint(M, FLinearColor::Gray);
		Meshes.Add(M);
		return All.Add(C);
	}
	if (Live.Num() == 0) return INDEX_NONE;
	const int32 Oldest = Live[0];
	Live.RemoveAt(0);
	Deactivate(Oldest);
	return Oldest;
}

void AEFPDebrisPool::Deactivate(int32 Index)
{
	UStaticMeshComponent* M = All[Index].Mesh;
	M->SetSimulatePhysics(false);
	M->SetVisibility(false);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AEFPDebrisPool::Spawn(const FVector& CenterUE, const FQuat& Rotation, const FVector& SourceSizeUE, float ChunkM,
	const FLinearColor& Color, const FVector& BaseVelMS, int32 Count)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Count; i++)
	{
		const int32 Idx = Take();
		if (Idx == INDEX_NONE) return;
		FChunk& C = All[Idx];
		const FVector Local(FMath::FRandRange(-0.4, 0.4) * SourceSizeUE.X, FMath::FRandRange(-0.4, 0.4) * SourceSizeUE.Y,
			FMath::FRandRange(-0.4, 0.4) * SourceSizeUE.Z);
		C.Mesh->SetWorldLocationAndRotation(CenterUE + Rotation.RotateVector(Local), FRotator(FMath::FRandRange(0, 360.), FMath::FRandRange(0, 360.), FMath::FRandRange(0, 360.)));
		C.Mesh->SetWorldScale3D(FVector(ChunkM * FMath::FRandRange(0.7, 1.3)));
		if (C.MID) C.MID->SetVectorParameterValue(TEXT("Color"), Color);
		C.Mesh->SetVisibility(true);
		C.Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		C.Mesh->SetSimulatePhysics(true);
		C.Mesh->SetMassOverrideInKg(NAME_None, 2.f, true);
		const FVector Vel = BaseVelMS + FMath::VRand() * FMath::FRandRange(0.0, 5.0) + FVector::UpVector * 2.0;
		C.Mesh->SetPhysicsLinearVelocity(Vel * EFP::M);
		C.Mesh->SetPhysicsAngularVelocityInRadians(FMath::VRand() * FMath::FRandRange(0.0, 10.0));
		C.DieAt = Now + FEFPTuning::Get().DebrisLifetime;
		Live.Add(Idx);
	}
}

void AEFPDebrisPool::Clear()
{
	for (int32 Idx : Live) { Deactivate(Idx); Free.Add(Idx); }
	Live.Reset();
}

void AEFPDebrisPool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = Live.Num() - 1; i >= 0; i--)
	{
		const int32 Idx = Live[i];
		if (Now >= All[Idx].DieAt)
		{
			Deactivate(Idx);
			Free.Add(Idx);
			Live.RemoveAt(i);
		}
	}
}
