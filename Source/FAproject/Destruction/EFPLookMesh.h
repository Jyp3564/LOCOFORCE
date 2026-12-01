// What a block looks like, as plain triangles in world space, so a katana cut can split the real mesh (2026-11-18,
// the user: the island's wood and stone are cut for real). The block's hidden box still decides the cut (spec:
// 카타나 - 자르기); this is only what each part then shows.

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

struct FEFPLookSection
{
	TArray<FVector> Vertices; // world, cm
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	UMaterialInterface* Material = nullptr; // (read and used within the same cut; never kept)
	bool bCap = false;                      // a cut face from an earlier cut
};

namespace EFPLookMesh
{
	/**
	 * Kit meshes a cut splits for real: closed (or nearly closed) solids, so the cut face closes over them. The rest
	 * (open panels, windows, crates) keep the flat-coloured part a cut has always made.
	 */
	FAPROJECT_API bool IsCuttable(const UStaticMesh* Mesh);

	/**
	 * The box the mesh's vertices really fill (LOD0). A kit piece is fitted to its block by this, not by the asset's
	 * stored bounds: the island's plank deck stores bounds 40% longer than its planks (2026-11-26: fitted by those,
	 * a deck drew short of its posts and seemed to hang in the air). The stored bounds when LOD0 can't be read.
	 */
	FAPROJECT_API FBox GeometryBox(const UStaticMesh* Mesh);

	/** LOD0 of every component, in world space, one section per mesh section. False if one can't be read. */
	FAPROJECT_API bool FromStaticMeshes(const TArray<TObjectPtr<UStaticMeshComponent>>& Looks, TArray<FEFPLookSection>& Out);

	/** A part's look (a procedural mesh) in world space; CapFlags marks its cut faces. Empty sections are skipped. */
	FAPROJECT_API void FromProcMesh(UProceduralMeshComponent* C, const TArray<bool>& CapFlags, TArray<FEFPLookSection>& Out);
}
