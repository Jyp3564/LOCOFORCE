// One part of a block the katana cut (spec: 카타나 - 자르기): a convex hull with its own physics body, the material and
// the durability left of the block it came from, and a cut face that glows for a moment. Its cut face is slippery
// for a while so the part above a slanted cut slides off. Falls, slides, shockwaves and blasts push it but never break
// it; only a kick breaks it (scored like a block of what it has left), or another cut splits it again.

#pragma once

#include "CoreMinimal.h"
#include "Destruction/EFPBlock.h"
#include "Destruction/EFPLookMesh.h"
#include "EFPBlockPiece.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UPhysicalMaterial;

UCLASS(NotPlaceable)
class FAPROJECT_API AEFPBlockPiece : public AEFPBlock
{
	GENERATED_BODY()

public:
	AEFPBlockPiece(const FObjectInitializer& ObjectInitializer);

	/**
	 * Call between SpawnActorDeferred and FinishSpawning, the actor placed at the hull's centroid without turn or
	 * scale. WorldHull: the part in world space (cm), its cut face last. Durability: what the block had left.
	 */
	void Setup(EBlockMaterial InMaterial, float InDurability, const FEFPPolyhedron& InWorldHull, float GlowSeconds, float SlipSeconds);

	/**
	 * Also call before FinishSpawning, after Setup: the look of what was cut (world space) and the side of the cut
	 * this part keeps (a point on the plane, the normal pointing into the part). The part shows that look cut along
	 * the plane, its cut face closed and glowing, instead of the flat-coloured box.
	 */
	void SetupLook(TArray<FEFPLookSection>&& WorldLook, const FVector& PlanePoint, const FVector& KeepNormal);
	/** The real mesh this part shows (null: it shows its flat-coloured box). */
	UProceduralMeshComponent* GetLookMesh() const { return LookMesh; }
	virtual bool GatherWorldLook(TArray<FEFPLookSection>& Out) const override;

	virtual FEFPPolyhedron WorldHull() const override;
	/** Hull in this actor's space (cm). */
	const FEFPPolyhedron& GetLocalHull() const { return LocalHull; }
	double GetVolumeM3() const;

	virtual void ApplyDamage(float Amount, const FVector& Direction) override {}

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float InitialDurability() const override { return StartDurability; }
	virtual void OnBreak(const FVector& HitDirection) override;

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UProceduralMeshComponent> Hull;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CutFaceMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> Slippery;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> LookMesh;
	/** Earlier cut faces carried over from what was cut: the inside colour, no glow. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OldCutMaterial;

private:
	void BuildMesh();
	void BuildLookMesh();
	/** Colour a fresh cut face settles to: the inside of the material. */
	FLinearColor CutRestColor() const;

	TArray<FEFPLookSection> PendingLook;
	FVector PendingPoint = FVector::ZeroVector;
	FVector PendingNormal = FVector::UpVector;
	TArray<bool> LookCaps;

	FEFPPolyhedron LocalHull;
	float StartDurability = 1.f;
	double GlowUntil = 0.0;
	double SlipUntil = 0.0;
	float GlowSeconds = 1.2f;
};
