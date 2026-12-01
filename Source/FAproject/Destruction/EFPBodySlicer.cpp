#include "Destruction/EFPBodySlicer.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPBlockPiece.h"
#include "Destruction/EFPLookMesh.h"
#include "Stage/EFPStage.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"

namespace EFPBodySlicer
{
	constexpr double MinPieceShare = 0.03;

	bool CanSlice(const AEFPDamageableBody* Body)
	{
		const AEFPBlock* Block = Cast<AEFPBlock>(Body);
		return IsValid(Block) && !Block->IsBroken() && !Block->IsGuard(); // (a boss's club is not cut)
	}

	bool Slice(AEFPDamageableBody* Body, const FEFPPlane& Plane, float GlowSeconds, float SlipSeconds, TArray<AEFPBlockPiece*>& OutPieces)
	{
		OutPieces.Reset();
		if (!CanSlice(Body)) return false;
		AEFPBlock* Block = CastChecked<AEFPBlock>(Body);
		FEFPPolyhedron Pos, Neg;
		FEFPPolygon Cut;
		if (!EFPConvexSlicer::Slice(Block->WorldHull(), Plane, Pos, Neg, Cut)) return false;
		const double VP = EFPConvexSlicer::Volume(Pos), VN = EFPConvexSlicer::Volume(Neg);
		if (FMath::Min(VP, VN) < MinPieceShare * (VP + VN)) return false;

		UWorld* World = Block->GetWorld();
		AEFPStage* Stage = Block->GetStage();
		const EBlockMaterial Material = Block->GetMaterialKind();
		const float Durability = Block->GetDurability();
		UPrimitiveComponent* Source = Block->GetBody();
		const bool bSimulating = Source && Source->IsSimulatingPhysics();
		const FVector Velocity = bSimulating ? Source->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		const FVector Spin = bSimulating ? Source->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
		const FString Name = Block->GetActorNameOrLabel();
		// The real mesh, when the block wears cuttable kit (logs, island planks, rocks): each part shows its side of it.
		TArray<FEFPLookSection> Look;
		const bool bLook = Block->GatherWorldLook(Look);
		const FVector PlanePoint = -Plane.N * Plane.D; // Dot(N, P) + D = 0, N unit
		// Out of the world before the parts come in: a physics step with both would fling the parts apart.
		Block->Destroy();

		for (int32 Side = 0; Side < 2; Side++)
		{
			const FEFPPolyhedron& Faces = Side == 0 ? Pos : Neg;
			const FTransform Xf(FQuat::Identity, EFPConvexSlicer::Centroid(Faces));
			AEFPBlockPiece* P = World->SpawnActorDeferred<AEFPBlockPiece>(AEFPBlockPiece::StaticClass(), Xf, Stage);
			if (!P) continue;
			P->Setup(Material, Durability, Faces, GlowSeconds, SlipSeconds);
			// (the positive part lies on the side the plane's normal points to)
			if (bLook) P->SetupLook(Side == 0 ? TArray<FEFPLookSection>(Look) : MoveTemp(Look), PlanePoint, Side == 0 ? Plane.N : -Plane.N);
			P->Bind(Stage);
			P->FinishSpawning(Xf);
#if WITH_EDITOR
			P->SetActorLabel(Name + (Side == 0 ? TEXT("_A") : TEXT("_B")));
#endif
			if (UPrimitiveComponent* C = P->GetBody())
			{
				C->SetPhysicsLinearVelocity(Velocity);
				C->SetPhysicsAngularVelocityInRadians(Spin);
			}
			if (Stage) Stage->AdoptBody(P);
			OutPieces.Add(P);
		}
		return OutPieces.Num() == 2;
	}
}
