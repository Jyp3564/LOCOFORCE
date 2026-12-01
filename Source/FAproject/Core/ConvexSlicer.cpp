#include "Core/ConvexSlicer.h"
#include "Algo/Reverse.h"

namespace
{
	constexpr double Eps = 1e-5;

	/** Sutherland–Hodgman clip of one convex polygon to one side of the plane. */
	FEFPPolygon Dedupe(const TArray<FVector>& Pts)
	{
		FEFPPolygon O;
		O.Reserve(Pts.Num());
		for (const FVector& P : Pts)
			if (O.Num() == 0 || (O.Last() - P).SizeSquared() > Eps * Eps) O.Add(P);
		if (O.Num() > 1 && (O[0] - O.Last()).SizeSquared() <= Eps * Eps) O.Pop();
		if (O.Num() < 3) O.Reset();
		return O;
	}

	FEFPPolygon Clip(const FEFPPolygon& Poly, const FEFPPlane& Plane, bool bKeepPositive, TArray<FVector>* CutPoints)
	{
		TArray<FVector> Out;
		Out.Reserve(Poly.Num() + 2);
		for (int32 i = 0; i < Poly.Num(); i++)
		{
			const FVector& A = Poly[i];
			const FVector& B = Poly[(i + 1) % Poly.Num()];
			double Da = Plane.Distance(A), Db = Plane.Distance(B);
			if (!bKeepPositive) { Da = -Da; Db = -Db; }
			const bool bInA = Da >= -Eps, bInB = Db >= -Eps;
			if (bInA) Out.Add(A);
			if (bInA != bInB)
			{
				const double T = Da / (Da - Db);
				const FVector X = FMath::Lerp(A, B, T);
				Out.Add(X);
				if (CutPoints) CutPoints->Add(X);
			}
			else if (bInA && FMath::Abs(Da) <= Eps && CutPoints) CutPoints->Add(A);
		}
		if (Out.Num() < 3) return FEFPPolygon();
		return Dedupe(Out);
	}

	/** Points on a plane, ordered around their centroid (convex). */
	FEFPPolygon OrderedPolygon(const TArray<FVector>& Pts, const FVector& Normal)
	{
		TArray<FVector> Unique;
		for (const FVector& P : Pts)
		{
			bool bDup = false;
			for (const FVector& Q : Unique) if ((P - Q).SizeSquared() < 1e-8) { bDup = true; break; }
			if (!bDup) Unique.Add(P);
		}
		if (Unique.Num() < 3) return FEFPPolygon();
		FVector C = FVector::ZeroVector;
		for (const FVector& P : Unique) C += P;
		C /= Unique.Num();
		const FVector Helper = FMath::Abs(Normal.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector;
		const FVector U = FVector::CrossProduct(Normal, Helper).GetSafeNormal();
		const FVector W = FVector::CrossProduct(Normal, U);
		Unique.Sort([&](const FVector& A, const FVector& B)
		{
			return FMath::Atan2(FVector::DotProduct(A - C, W), FVector::DotProduct(A - C, U))
				< FMath::Atan2(FVector::DotProduct(B - C, W), FVector::DotProduct(B - C, U));
		});
		return Unique;
	}

	void Orient(FEFPPolygon& Poly, const FVector& Outward)
	{
		if (FVector::DotProduct(EFPConvexSlicer::FaceNormal(Poly), Outward) < 0.0) Algo::Reverse(Poly);
	}
}

namespace EFPConvexSlicer
{
	FEFPPolyhedron Box(const FVector& Center, const FVector& Size)
	{
		const FVector H = Size * 0.5;
		auto P = [&](double X, double Y, double Z) { return Center + FVector(X * H.X, Y * H.Y, Z * H.Z); };
		// Each face's cross(b - a, c - a) points out of the box.
		return {
			{ P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1) },     // +X
			{ P(-1, -1, 1), P(-1, 1, 1), P(-1, 1, -1), P(-1, -1, -1) }, // -X
			{ P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1), P(1, 1, -1) },     // +Y
			{ P(-1, -1, 1), P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1) }, // -Y
			{ P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1) },     // +Z
			{ P(1, -1, -1), P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1) }, // -Z
		};
	}

	bool Slice(const FEFPPolyhedron& Faces, const FEFPPlane& Plane, FEFPPolyhedron& OutPositive,
		FEFPPolyhedron& OutNegative, FEFPPolygon& OutCut)
	{
		OutPositive.Reset();
		OutNegative.Reset();
		OutCut.Reset();
		bool bAnyPos = false, bAnyNeg = false;
		for (const FEFPPolygon& F : Faces)
			for (const FVector& V : F)
			{
				const double D = Plane.Distance(V);
				if (D > Eps) bAnyPos = true;
				else if (D < -Eps) bAnyNeg = true;
			}
		if (!bAnyPos || !bAnyNeg) return false;

		TArray<FVector> CutPoints;
		for (const FEFPPolygon& F : Faces)
		{
			FEFPPolygon P = Clip(F, Plane, true, &CutPoints);
			FEFPPolygon N = Clip(F, Plane, false, nullptr);
			if (P.Num() > 0) OutPositive.Add(MoveTemp(P));
			if (N.Num() > 0) OutNegative.Add(MoveTemp(N));
		}
		OutCut = OrderedPolygon(CutPoints, Plane.N);
		if (OutCut.Num() == 0)
		{
			OutPositive.Reset();
			OutNegative.Reset();
			return false;
		}
		// The positive part's cap faces against the normal, the negative part's along it.
		FEFPPolygon CapPos = OutCut;
		Orient(CapPos, -Plane.N);
		FEFPPolygon CapNeg = OutCut;
		Orient(CapNeg, Plane.N);
		OutPositive.Add(MoveTemp(CapPos));
		OutNegative.Add(MoveTemp(CapNeg));
		return true;
	}

	FEFPPolygon ClipToBounds(const FEFPPolygon& Poly, const FBox& B)
	{
		const FEFPPlane Planes[] = {
			FEFPPlane(FVector(-1, 0, 0), B.Max), FEFPPlane(FVector(1, 0, 0), B.Min),
			FEFPPlane(FVector(0, -1, 0), B.Max), FEFPPlane(FVector(0, 1, 0), B.Min),
			FEFPPlane(FVector(0, 0, -1), B.Max), FEFPPlane(FVector(0, 0, 1), B.Min),
		};
		FEFPPolygon P = Poly;
		for (const FEFPPlane& Pl : Planes)
		{
			if (P.Num() == 0) break;
			P = Clip(P, Pl, true, nullptr);
		}
		return P;
	}

	FVector FaceNormal(const FEFPPolygon& Poly)
	{
		FVector N = FVector::ZeroVector;
		for (int32 i = 1; i + 1 < Poly.Num(); i++)
			N += FVector::CrossProduct(Poly[i] - Poly[0], Poly[i + 1] - Poly[0]);
		return N.GetSafeNormal();
	}

	double Volume(const FEFPPolyhedron& Faces)
	{
		// Divergence theorem over a fan of each face.
		double V = 0.0;
		for (const FEFPPolygon& F : Faces)
			for (int32 i = 1; i + 1 < F.Num(); i++)
				V += FVector::DotProduct(F[0], FVector::CrossProduct(F[i], F[i + 1])) / 6.0;
		return FMath::Abs(V);
	}

	FVector Centroid(const FEFPPolyhedron& Faces)
	{
		FVector C = FVector::ZeroVector;
		int32 N = 0;
		for (const FEFPPolygon& F : Faces)
			for (const FVector& P : F) { C += P; N++; }
		return N > 0 ? C / N : FVector::ZeroVector;
	}
}

namespace EFPKatanaMath
{
	void BladeAxes(FVector Dir, float AngleDeg, FVector& OutSweep, FVector& OutNormal)
	{
		Dir.Normalize();
		const FVector Up = FMath::Abs(FVector::DotProduct(Dir, FVector::UpVector)) > 0.95 ? FVector::ForwardVector : FVector::UpVector;
		const FVector Right = FVector::CrossProduct(Up, Dir).GetSafeNormal();
		const FVector ScreenUp = FVector::CrossProduct(Dir, Right);
		const double A = FMath::DegreesToRadians(AngleDeg);
		OutSweep = (Right * FMath::Cos(A) - ScreenUp * FMath::Sin(A)).GetSafeNormal(); // upper left -> lower right
		OutNormal = FVector::CrossProduct(Dir, OutSweep).GetSafeNormal();
	}
}
