// The ride line down the launch rail. Built by probing the rail surface straight down every 0.5 m from the start
// marker to the lip marker, then lightly smoothed, so any rail shape works as long as its top collides as Ground.

#pragma once

#include "CoreMinimal.h"

class UWorld;

struct FAPROJECT_API FEFPRampPath
{
	/** Points in Unreal world space (cm). */
	TArray<FVector> Points;
	TArray<double> Distances;
	double Length = 0.0;

	bool IsValid() const { return Points.Num() >= 2; }
	const FVector& Start() const { return Points[0]; }
	const FVector& End() const { return Points.Last(); }

	/** Probes the Ground surface between Start and End (Unreal cm). SpacingM in metres. */
	static FEFPRampPath Build(UWorld* World, const FVector& Start, const FVector& End, float SpacingM = 0.5f, float ProbeHeightM = 80.f);
	/** From points already on the surface (tests, analytic rails). Applies the same smoothing. */
	static FEFPRampPath FromPoints(const TArray<FVector>& Raw);

	/** Point and unit tangent at a distance (cm) along the path. */
	FVector Evaluate(double Distance, FVector& OutTangent) const;
};
