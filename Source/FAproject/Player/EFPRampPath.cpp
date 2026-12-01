#include "Player/EFPRampPath.h"
#include "Core/EFPTypes.h"
#include "Core/EFPCollision.h"
#include "Engine/World.h"
#include "Algo/BinarySearch.h"

FEFPRampPath FEFPRampPath::FromPoints(const TArray<FVector>& Raw)
{
	FEFPRampPath P;
	// Light smoothing (each height averaged with its neighbours) so surface noise doesn't jolt the rider.
	for (int32 i = 0; i < Raw.Num(); i++)
	{
		const int32 A = FMath::Max(0, i - 1), B = FMath::Min(Raw.Num() - 1, i + 1);
		FVector Q = Raw[i];
		Q.Z = (Raw[A].Z + Raw[i].Z + Raw[B].Z) / 3.0;
		P.Points.Add(Q);
	}
	double D = 0.0;
	P.Distances.Add(0.0);
	for (int32 i = 1; i < P.Points.Num(); i++)
	{
		D += FVector::Distance(P.Points[i - 1], P.Points[i]);
		P.Distances.Add(D);
	}
	P.Length = D;
	return P;
}

FEFPRampPath FEFPRampPath::Build(UWorld* World, const FVector& Start, const FVector& End, float SpacingM, float ProbeHeightM)
{
	FVector Flat = End - Start;
	Flat.Z = 0.0;
	const int32 N = FMath::Max(2, FMath::CeilToInt(Flat.Size() / (SpacingM * EFP::M)));
	const double Top = FMath::Max(Start.Z, End.Z) + ProbeHeightM * EFP::M;
	FCollisionObjectQueryParams Ground;
	Ground.AddObjectTypesToQuery(EFPCollision::Ground);
	TArray<FVector> Raw;
	Raw.Reserve(N + 1);
	for (int32 i = 0; i <= N; i++)
	{
		FVector P = FMath::Lerp(Start, End, (double)i / N);
		FHitResult Hit;
		const FVector From(P.X, P.Y, Top);
		if (World && World->LineTraceSingleByObjectType(Hit, From, From - FVector(0, 0, Top - P.Z + 50.0 * EFP::M), Ground))
			P.Z = Hit.ImpactPoint.Z;
		Raw.Add(P);
	}
	return FromPoints(Raw);
}

FVector FEFPRampPath::Evaluate(double Distance, FVector& OutTangent) const
{
	Distance = FMath::Clamp(Distance, 0.0, Length);
	int32 i = Algo::LowerBound(Distances, Distance);
	i = FMath::Clamp(i, 1, Points.Num() - 1);
	const double Seg = Distances[i] - Distances[i - 1];
	const double T = Seg > 0.0 ? (Distance - Distances[i - 1]) / Seg : 0.0;
	OutTangent = (Points[i] - Points[i - 1]).GetSafeNormal();
	return FMath::Lerp(Points[i - 1], Points[i], T);
}
