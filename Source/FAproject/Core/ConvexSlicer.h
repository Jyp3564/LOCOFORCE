// Plane cuts on convex polyhedra (a box, or a piece of an earlier cut). A polyhedron is a list of faces; each face
// is a convex polygon whose normal cross(b - a, c - a) points outward. Pure geometry in any units: unit-tested, and
// what the katana uses at runtime.

#pragma once

#include "CoreMinimal.h"

/** Plane with signed distance Dot(N, P) + D (Unity's Plane convention). */
struct FEFPPlane
{
	FVector N = FVector::UpVector;
	double D = 0.0;

	FEFPPlane() = default;
	FEFPPlane(const FVector& Normal, const FVector& Point) : N(Normal.GetSafeNormal()), D(-FVector::DotProduct(N, Point)) {}
	double Distance(const FVector& P) const { return FVector::DotProduct(N, P) + D; }
};

using FEFPPolygon = TArray<FVector>;
using FEFPPolyhedron = TArray<FEFPPolygon>;

namespace EFPConvexSlicer
{
	FAPROJECT_API FEFPPolyhedron Box(const FVector& Center, const FVector& Size);

	/**
	 * Cuts Faces with the plane. Positive is the part on the side the normal points to. Each part is closed with
	 * the cut polygon. Returns false when the plane misses.
	 */
	FAPROJECT_API bool Slice(const FEFPPolyhedron& Faces, const FEFPPlane& Plane, FEFPPolyhedron& OutPositive,
		FEFPPolyhedron& OutNegative, FEFPPolygon& OutCut);

	/** A convex polygon cut down to an axis-aligned box; empty when nothing is left. */
	FAPROJECT_API FEFPPolygon ClipToBounds(const FEFPPolygon& Poly, const FBox& Bounds);

	FAPROJECT_API FVector FaceNormal(const FEFPPolygon& Poly);
	FAPROJECT_API double Volume(const FEFPPolyhedron& Faces);
	FAPROJECT_API FVector Centroid(const FEFPPolyhedron& Faces);
}

namespace EFPKatanaMath
{
	/**
	 * The fixed diagonal of a slash along Dir: Sweep runs across the screen from upper left to lower right,
	 * AngleDeg below the horizontal; Normal is the cut plane's normal (the plane holds Dir and Sweep). Up is +Z.
	 */
	FAPROJECT_API void BladeAxes(FVector Dir, float AngleDeg, FVector& OutSweep, FVector& OutNormal);
}
