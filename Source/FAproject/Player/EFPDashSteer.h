// Steering a dash (spec 돌진 중 미세 조향, 2026-11-21; WASD 2026-11-22): the kick's dash and the katana's charge go
// straight down the aim, but A / D turn them a little left / right and W / S a little up / down while held - to put
// right a metre or two, not to aim again. Pure maths on the input, so the rules tests can run it without a world.
// (Until 2026-11-22 W turned it down and nothing turned it up; the user asked for W up, S down.)

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTuning.h"

struct FEFPDashSteer
{
	/** The way the dash started (unit). */
	FVector StartDir = FVector::ForwardVector;
	/** Turned so far (deg): yaw + right, pitch + up (-DashSteerMaxDown..DashSteerMaxUp). */
	float YawDeg = 0.f;
	float PitchDeg = 0.f;
	/** How long the current press has been held (s; the turn eases in over the ramp time). */
	float YawHeld = 0.f;
	float PitchHeld = 0.f;
	int32 YawSign = 0;
	int32 PitchSign = 0;
	/** Keys already down when the dash started (the glide's W dive or S flare, a turn) count only once pressed again. */
	int32 YawBlockedSign = 0;
	int32 PitchBlockedSign = 0;

	static int32 SignOf(float V) { return V > 0.5f ? 1 : V < -0.5f ? -1 : 0; }

	/** Input: X = D - A (-1..1), Y = W - S (+1 W). */
	void Begin(const FVector& Dir, const FVector2D& InputNow)
	{
		StartDir = Dir.GetSafeNormal();
		YawDeg = PitchDeg = YawHeld = PitchHeld = 0.f;
		YawSign = PitchSign = 0;
		YawBlockedSign = SignOf(InputNow.X);
		PitchBlockedSign = SignOf(InputNow.Y);
	}

	/** How far (deg) a press held from Held to Held + Dt turns: the rate eased in (smoothstep) over the ramp. */
	static float Turned(float Held, float Dt)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		const float Ramp = FMath::Max(1e-4f, T.DashSteerRampTime);
		const float A = FMath::Clamp((Held + Dt * 0.5f) / Ramp, 0.f, 1.f);
		return T.DashSteerRate * A * A * (3.f - 2.f * A) * Dt;
	}

	/** One axis: the key's sign now (blocked until let go), the turn eased in while held, clamped to [Lo, Hi]. */
	static void Axis(int32 Side, int32& Blocked, int32& Sign, float& Held, float& Deg, float Lo, float Hi, float Dt)
	{
		if (Side != Blocked) Blocked = 0; // let go (or the other key): free from now on
		const int32 Live = Blocked != 0 ? 0 : Side;
		if (Live != Sign) { Sign = Live; Held = 0.f; }
		if (Sign == 0) return;
		Deg = FMath::Clamp(Deg + Sign * Turned(Held, Dt), Lo, Hi);
		Held += Dt;
	}

	/** One step with the input now; returns the way to go this step. */
	FVector Step(const FVector2D& Input, float Dt)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		Axis(SignOf(Input.X), YawBlockedSign, YawSign, YawHeld, YawDeg, -T.DashSteerMaxYaw, T.DashSteerMaxYaw, Dt);
		Axis(SignOf(Input.Y), PitchBlockedSign, PitchSign, PitchHeld, PitchDeg, -T.DashSteerMaxDown, T.DashSteerMaxUp, Dt);
		return Direction();
	}

	/** Something has been steered (until then the dash is left exactly as it started). */
	bool IsTurned() const { return YawDeg != 0.f || PitchDeg != 0.f; }

	/** The start direction turned by what has been steered (exactly the start while nothing has). */
	FVector Direction() const
	{
		if (YawDeg == 0.f && PitchDeg == 0.f) return StartDir;
		FRotator R = StartDir.Rotation();
		R.Yaw += YawDeg;
		R.Pitch = FMath::Clamp(R.Pitch + PitchDeg, -89.9f, 89.9f);
		return R.Vector();
	}
};
