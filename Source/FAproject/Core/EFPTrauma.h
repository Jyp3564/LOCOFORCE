// Camera shake as trauma (2026-11-25, docs/타격감보고서.md 3순위; Eiserloh, GDC 2016 "Juicing Your Cameras With Math"):
// hits add trauma (0..1), it drains linearly in real time, and the shake is trauma² of a smooth noise - mostly turning
// the camera (in 3D a turn reads as weight, a position jitter as the screen trembling), with a little offset.

#pragma once

#include "CoreMinimal.h"

struct FEFPTrauma
{
	float Trauma = 0.f;
	double At = 0.0;

	/** Add trauma (clamped to 1) at real time Now. */
	void Add(float Amount, double Now)
	{
		Drain(Now);
		Trauma = FMath::Clamp(Trauma + Amount, 0.f, 1.f);
	}

	/** Drains PerSecond per real second since the last call. */
	void Drain(double Now, float PerSecond = 1.f)
	{
		if (Now > At) Trauma = FMath::Max(0.f, Trauma - PerSecond * (float)(Now - At));
		At = Now;
	}

	/** The shake's size now: trauma². */
	float Shake() const { return Trauma * Trauma; }

	/** This frame's turn (deg) and offset (the same units as MaxOffset), noise at Frequency Hz. */
	void Sample(double Now, float MaxPitchYaw, float MaxRoll, float MaxOffset, float Frequency, FRotator& OutTurn, FVector& OutOffset) const
	{
		const float S = Shake();
		if (S <= 0.f) { OutTurn = FRotator::ZeroRotator; OutOffset = FVector::ZeroVector; return; }
		const float X = (float)FMath::Fmod(Now * Frequency, 10000.0);
		auto N = [X](float Seed) { return FMath::PerlinNoise1D(X + Seed); }; // about -1..1, smooth
		OutTurn = FRotator(MaxPitchYaw * S * N(11.3f), MaxPitchYaw * S * N(57.1f), MaxRoll * S * N(93.7f));
		OutOffset = FVector(N(131.9f), N(171.3f), N(213.7f)) * (MaxOffset * S);
	}
};
