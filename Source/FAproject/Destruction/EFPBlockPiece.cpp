#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPDebrisPool.h"
#include "Stage/EFPStage.h"
#include "Core/EFPAssets.h"
#include "Core/EFPCollision.h"
#include "Core/EFPTuning.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/World.h"

namespace
{
	const FLinearColor CutGlow(2.2f, 1.7f, 0.9f); // a hot fresh cut, fading to the material in GlowSeconds
}

AEFPBlockPiece::AEFPBlockPiece(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.DoNotCreateDefaultSubobject(TEXT("Mesh")))
{
	Hull = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Hull"));
	RootComponent = Hull;
	Body = Hull;
	Hull->bUseComplexAsSimpleCollision = false;
	EFPCollision::SetupDamageableBody(Hull, EFPCollision::Block);
	Hull->SetSimulatePhysics(true);
	Hull->BodyInstance.bUseCCD = true;
}

void AEFPBlockPiece::Setup(EBlockMaterial InMaterial, float InDurability, const FEFPPolyhedron& InWorldHull, float InGlowSeconds, float SlipSeconds)
{
	Material = InMaterial;
	StartDurability = FMath::Max(1.f, InDurability);
	GlowSeconds = InGlowSeconds;
	const FVector Centre = EFPConvexSlicer::Centroid(InWorldHull);
	LocalHull = InWorldHull;
	for (FEFPPolygon& Face : LocalHull)
		for (FVector& P : Face) P -= Centre;
	BuildMesh();
	Hull->SetMassOverrideInKg(NAME_None, FMath::Max(0.1f, (float)GetVolumeM3() * FEFPMaterialSpec::Get(Material).Density), true);
	// (timed from BeginPlay; kept here as lengths)
	GlowUntil = InGlowSeconds;
	SlipUntil = SlipSeconds;
}

double AEFPBlockPiece::GetVolumeM3() const
{
	return EFPConvexSlicer::Volume(LocalHull) / (EFP::M * EFP::M * EFP::M);
}

FEFPPolyhedron AEFPBlockPiece::WorldHull() const
{
	FEFPPolyhedron Out = LocalHull;
	const FTransform Xf = GetActorTransform();
	for (FEFPPolygon& Face : Out)
		for (FVector& P : Face) P = Xf.TransformPosition(P);
	return Out;
}

void AEFPBlockPiece::BuildMesh()
{
	// Section 0: the block's own faces. Section 1: the cut face (the slicer closes each part with it, last), lifted a
	// hair so it draws over nothing. Flat-shaded fans; the slicer's faces wind outward the way Unreal draws fronts.
	auto AddFace = [](const FEFPPolygon& Face, const FVector& Lift, TArray<FVector>& V, TArray<int32>& T, TArray<FVector>& N)
	{
		if (Face.Num() < 3) return;
		const FVector Normal = EFPConvexSlicer::FaceNormal(Face);
		const int32 Base = V.Num();
		for (const FVector& P : Face)
		{
			V.Add(P + Lift);
			N.Add(Normal);
		}
		for (int32 i = 1; i + 1 < Face.Num(); i++)
		{
			T.Add(Base);
			T.Add(Base + i);
			T.Add(Base + i + 1);
		}
	};
	TArray<FVector> V0, N0, V1, N1;
	TArray<int32> T0, T1;
	for (int32 f = 0; f + 1 < LocalHull.Num(); f++) AddFace(LocalHull[f], FVector::ZeroVector, V0, T0, N0);
	if (LocalHull.Num() > 0)
	{
		const FEFPPolygon& Cap = LocalHull.Last();
		AddFace(Cap, EFPConvexSlicer::FaceNormal(Cap) * 0.3, V1, T1, N1);
	}
	const TArray<FVector2D> NoUV;
	const TArray<FLinearColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;
	Hull->CreateMeshSection_LinearColor(0, V0, T0, N0, NoUV, NoColors, NoTangents, false);
	Hull->CreateMeshSection_LinearColor(1, V1, T1, N1, NoUV, NoColors, NoTangents, false);

	// Physics: the exact convex part.
	TArray<FVector> Points;
	for (const FEFPPolygon& Face : LocalHull)
		for (const FVector& P : Face) Points.AddUnique(P);
	Hull->ClearCollisionConvexMeshes();
	Hull->AddCollisionConvexMesh(Points);

	const FLinearColor Base = FEFPMaterialSpec::Get(Material).Color;
	if (UMaterialInterface* M = EFPAssets::BaseMaterial())
	{
		UMaterialInstanceDynamic* Outer = UMaterialInstanceDynamic::Create(M, this);
		Outer->SetVectorParameterValue(TEXT("Color"), Base);
		Hull->SetMaterial(0, Outer);
		CutFaceMaterial = UMaterialInstanceDynamic::Create(M, this);
		CutFaceMaterial->SetVectorParameterValue(TEXT("Color"), CutGlow);
		Hull->SetMaterial(1, CutFaceMaterial);
	}
}

void AEFPBlockPiece::SetupLook(TArray<FEFPLookSection>&& WorldLook, const FVector& PlanePoint, const FVector& KeepNormal)
{
	// (built in BeginPlay, once the part stands where it was spawned)
	PendingLook = MoveTemp(WorldLook);
	PendingPoint = PlanePoint;
	PendingNormal = KeepNormal.GetSafeNormal();
}

FLinearColor AEFPBlockPiece::CutRestColor() const
{
	if (!LookMesh) return FEFPMaterialSpec::Get(Material).Color * 1.15f;
	switch (Material)
	{
	case EBlockMaterial::Wood: return FLinearColor(0.62f, 0.45f, 0.26f);  // fresh-cut wood
	case EBlockMaterial::Stone: return FLinearColor(0.36f, 0.34f, 0.31f); // the inside of the rock
	default: return FEFPMaterialSpec::Get(Material).Color * 1.15f;
	}
}

void AEFPBlockPiece::BuildLookMesh()
{
	// The real mesh of what was cut, split along the cut (2026-11-18, the user): the part keeps its own side, closed
	// with a cut face that glows and settles to the inside colour. Its physics stays the convex part (Hull), now
	// hidden; the look follows it as a child and never collides.
	if (PendingLook.Num() == 0) return;
	TArray<FEFPLookSection> Look = MoveTemp(PendingLook);
	PendingLook.Reset();

	LookMesh = NewObject<UProceduralMeshComponent>(this, TEXT("Look"));
	LookMesh->SetupAttachment(Hull);
	LookMesh->bUseComplexAsSimpleCollision = false;
	LookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LookMesh->RegisterComponent();

	const FLinearColor Rest = CutRestColor();
	if (UMaterialInterface* M = EFPAssets::BaseMaterial())
	{
		OldCutMaterial = UMaterialInstanceDynamic::Create(M, this);
		OldCutMaterial->SetVectorParameterValue(TEXT("Color"), Rest);
	}
	const FTransform ToLocal = LookMesh->GetComponentTransform().Inverse();
	const TArray<FColor> NoColors;
	LookCaps.Reset();
	for (const FEFPLookSection& S : Look)
	{
		TArray<FVector> V, N;
		TArray<FProcMeshTangent> T;
		V.Reserve(S.Vertices.Num());
		for (const FVector& P : S.Vertices) V.Add(ToLocal.TransformPosition(P));
		for (const FVector& D : S.Normals) N.Add(ToLocal.TransformVectorNoScale(D));
		for (const FProcMeshTangent& G : S.Tangents) T.Add(FProcMeshTangent(ToLocal.TransformVectorNoScale(G.TangentX), G.bFlipTangentY));
		const int32 Index = LookCaps.Num();
		LookMesh->CreateMeshSection(Index, V, S.Triangles, N, S.UVs, NoColors, T, false);
		LookMesh->SetMaterial(Index, S.bCap ? (UMaterialInterface*)OldCutMaterial : S.Material);
		LookCaps.Add(S.bCap);
	}

	const int32 Before = LookMesh->GetNumSections();
	UProceduralMeshComponent* NoOtherHalf = nullptr;
	UKismetProceduralMeshLibrary::SliceProceduralMesh(LookMesh, PendingPoint, PendingNormal, false, NoOtherHalf,
		EProcMeshSliceCapOption::CreateNewSectionForCap, CutFaceMaterial);
	for (int32 I = LookCaps.Num(); I < LookMesh->GetNumSections(); I++) LookCaps.Add(I >= Before);

	bool bAny = false;
	for (int32 I = 0; I < LookMesh->GetNumSections() && !bAny; I++)
		if (const FProcMeshSection* Sec = LookMesh->GetProcMeshSection(I)) bAny = Sec->ProcIndexBuffer.Num() > 0;
	if (!bAny)
	{
		// Nothing of the look on this side (it never reached this corner of the box): show the box as before.
		LookMesh->DestroyComponent();
		LookMesh = nullptr;
		LookCaps.Reset();
		return;
	}
	Hull->SetVisibility(false, false);
}

bool AEFPBlockPiece::GatherWorldLook(TArray<FEFPLookSection>& Out) const
{
	Out.Reset();
	if (!LookMesh) return false;
	EFPLookMesh::FromProcMesh(LookMesh, LookCaps, Out);
	return Out.Num() > 0;
}

void AEFPBlockPiece::BeginPlay()
{
	Super::BeginPlay(); // (puts the body to sleep, as for every stage body)
	BuildLookMesh();
	const double Now = GetWorld()->GetTimeSeconds();
	GlowUntil = Now + GlowUntil;
	SlipUntil = Now + SlipUntil;
	// A cut face as slick as ice for a while: the part above a slanted cut slides off instead of sitting on it.
	if (SlipUntil > Now)
	{
		Slippery = NewObject<UPhysicalMaterial>(this);
		Slippery->Friction = 0.f;
		Slippery->StaticFriction = 0.f;
		Slippery->FrictionCombineMode = EFrictionCombineMode::Min;
		Hull->SetPhysMaterialOverride(Slippery);
	}
	Hull->WakeRigidBody(); // parts fall at once
}

void AEFPBlockPiece::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	if (CutFaceMaterial && GlowUntil > 0.0)
	{
		const float K = FMath::Clamp((float)((GlowUntil - Now) / FMath::Min(0.5f, GlowSeconds)), 0.f, 1.f);
		CutFaceMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(CutRestColor(), CutGlow, K));
		if (K <= 0.f) GlowUntil = 0.0;
	}
	if (Slippery && SlipUntil > 0.0 && Now >= SlipUntil)
	{
		SlipUntil = 0.0;
		Hull->SetPhysMaterialOverride(nullptr);
	}
}

void AEFPBlockPiece::OnBreak(const FVector& HitDirection)
{
	const FEFPTuning& T = Tuning();
	const FEFPMaterialSpec& Spec = FEFPMaterialSpec::Get(Material);
	if (Stage && Stage->GetDebris())
	{
		const FBox B = Hull->Bounds.GetBox();
		const FVector Size = B.GetSize();
		const float Chunk = FMath::Clamp((float)(Size.GetMin() / EFP::M) * Spec.DebrisScale, 0.12f, 0.5f);
		const int32 Count = FMath::RandRange(T.DebrisPerBlockMin / 2 + 1, T.DebrisPerBlockMax / 2 + 1);
		Stage->GetDebris()->Spawn(B.GetCenter(), FQuat::Identity, Size, Chunk, Spec.Color, GetVelocityMS() + HitDirection * 6.f, Count);
	}
	Destroy();
}
