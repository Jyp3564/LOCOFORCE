#include "Destruction/EFPLookMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"

namespace
{
	FVector V3(const FVector4f& V) { return FVector(V.X, V.Y, V.Z); }
}

namespace EFPLookMesh
{
	bool IsCuttable(const UStaticMesh* Mesh)
	{
		// Checked with a boundary-edge count (open edges after welding LOD0 positions, 2026-11-18): the log bundle and
		// single log have a few at the rope ends, the plank deck and both rocks none. Tools/Env/make_island_kit.py
		// gives them CPU access, which a cooked build needs to read them.
		static const TCHAR* const Paths[] = {
			TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog3.PillarLog3"),
			TEXT("/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog1.PillarLog1"),
			TEXT("/Game/Cabin_Lake/Meshes/Modules/SM_Modules_plank_04.SM_Modules_plank_04"),
			TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_01.SM_rock_01"),
			TEXT("/Game/Cabin_Lake/Meshes/rocks/SM_rock_02.SM_rock_02"),
		};
		if (!Mesh) return false;
		const FString Path = Mesh->GetPathName();
		for (const TCHAR* P : Paths)
			if (Path == P) return true;
		return false;
	}

	FBox GeometryBox(const UStaticMesh* Mesh)
	{
		if (!Mesh) return FBox(ForceInit);
		// (a kit mesh is fitted to hundreds of blocks: read once)
		static TMap<TWeakObjectPtr<const UStaticMesh>, FBox> Known;
		if (const FBox* Found = Known.Find(Mesh)) return *Found;
		FBox Box(ForceInit);
		const FStaticMeshRenderData* RD = Mesh->GetRenderData();
		// Only the cuttable kit: those keep their vertices in main memory in a cooked build too (Allow CPU Access), so
		// the editor and the game fit them alike; every other mesh goes by its stored bounds in both.
		bool bRead = IsCuttable(Mesh) && RD && RD->LODResources.IsValidIndex(0);
#if !WITH_EDITOR
		bRead = bRead && Mesh->bAllowCPUAccess;
#endif
		if (bRead)
		{
			const FPositionVertexBuffer& Pos = RD->LODResources[0].VertexBuffers.PositionVertexBuffer;
			if (Pos.GetVertexData())
				for (uint32 I = 0; I < Pos.GetNumVertices(); I++) Box += (FVector)Pos.VertexPosition(I);
		}
		if (!Box.IsValid) Box = Mesh->GetBoundingBox();
		Known.Add(Mesh, Box);
		return Box;
	}

	bool FromStaticMeshes(const TArray<TObjectPtr<UStaticMeshComponent>>& Looks, TArray<FEFPLookSection>& Out)
	{
		Out.Reset();
		for (const UStaticMeshComponent* C : Looks)
		{
			UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
			if (!Mesh) return false;
#if !WITH_EDITOR
			if (!Mesh->bAllowCPUAccess) return false; // its vertices left main memory once they went to the GPU
#endif
			const FStaticMeshRenderData* RD = Mesh->GetRenderData();
			if (!RD || !RD->LODResources.IsValidIndex(0)) return false;
			const FStaticMeshLODResources& LOD = RD->LODResources[0]; // (a Nanite mesh's fallback)
			const FPositionVertexBuffer& Pos = LOD.VertexBuffers.PositionVertexBuffer;
			const FStaticMeshVertexBuffer& Attr = LOD.VertexBuffers.StaticMeshVertexBuffer;
			if (Pos.GetNumVertices() == 0 || !Pos.GetVertexData() || !const_cast<FStaticMeshVertexBuffer&>(Attr).GetTangentData()) return false;
			const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
			if (Indices.Num() == 0) return false;

			// Normals go through the inverse scale, tangents through the scale (the pieces are scaled unevenly).
			const FTransform Xf = C->GetComponentTransform();
			const FVector Scale = Xf.GetScale3D();
			const FVector InvScale(Scale.X != 0.0 ? 1.0 / Scale.X : 0.0, Scale.Y != 0.0 ? 1.0 / Scale.Y : 0.0, Scale.Z != 0.0 ? 1.0 / Scale.Z : 0.0);
			const FQuat Rot = Xf.GetRotation();
			const bool bUV = Attr.GetNumTexCoords() > 0;

			for (const FStaticMeshSection& Sec : LOD.Sections)
			{
				FEFPLookSection& S = Out.AddDefaulted_GetRef();
				S.Material = C->GetMaterial(Sec.MaterialIndex);
				TMap<uint32, int32> Remap;
				const uint32 End = Sec.FirstIndex + Sec.NumTriangles * 3;
				for (uint32 I = Sec.FirstIndex; I < End; I++)
				{
					const uint32 V = Indices[I];
					if (const int32* Found = Remap.Find(V))
					{
						S.Triangles.Add(*Found);
						continue;
					}
					const int32 New = S.Vertices.Add(Xf.TransformPosition((FVector)Pos.VertexPosition(V)));
					S.Normals.Add(Rot.RotateVector(V3(Attr.VertexTangentZ(V)) * InvScale).GetSafeNormal());
					S.Tangents.Add(FProcMeshTangent(Rot.RotateVector(V3(Attr.VertexTangentX(V)) * Scale).GetSafeNormal(), false));
					S.UVs.Add(bUV ? FVector2D(Attr.GetVertexUV(V, 0)) : FVector2D::ZeroVector);
					Remap.Add(V, New);
					S.Triangles.Add(New);
				}
			}
		}
		return Out.Num() > 0;
	}

	void FromProcMesh(UProceduralMeshComponent* C, const TArray<bool>& CapFlags, TArray<FEFPLookSection>& Out)
	{
		Out.Reset();
		if (!C) return;
		const FTransform Xf = C->GetComponentTransform();
		for (int32 I = 0; I < C->GetNumSections(); I++)
		{
			const FProcMeshSection* Sec = C->GetProcMeshSection(I);
			if (!Sec || Sec->ProcIndexBuffer.Num() == 0) continue;
			FEFPLookSection& S = Out.AddDefaulted_GetRef();
			S.Material = C->GetMaterial(I);
			S.bCap = CapFlags.IsValidIndex(I) && CapFlags[I];
			for (const FProcMeshVertex& V : Sec->ProcVertexBuffer)
			{
				S.Vertices.Add(Xf.TransformPosition(V.Position));
				S.Normals.Add(Xf.TransformVectorNoScale(V.Normal));
				S.Tangents.Add(FProcMeshTangent(Xf.TransformVectorNoScale(V.Tangent.TangentX), V.Tangent.bFlipTangentY));
				S.UVs.Add(V.UV0);
			}
			for (const uint32 T : Sec->ProcIndexBuffer) S.Triangles.Add((int32)T);
		}
	}
}
