// The playable characters blink (the user, 2026-11-29): every few seconds the lids close and open, now and then
// twice in a row. Driven on the face's own shape keys, imported as morph targets since that day
// (Tools/Characters/import_characters.py): Grandma's is "Eye_Blink" (both eyes), RyuPerf's and Ryu's are ARKit's
// "eyeBlinkLeft" / "eyeBlinkRight". A body without them just doesn't blink.
//
// One per body; Tick it with the time the body lives on (the select and the title run it on real time).

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/EFPTuning.h"

struct FEFPBlink
{
	/** Lids' way down, their rest shut, their way back up (s). */
	static constexpr float Close = 0.06f, Shut = 0.03f, Open = 0.11f;

	void Tick(USkeletalMeshComponent* Body, float Dt)
	{
		if (!Body) return;
		if (Wait < 0.f) Wait = FMath::FRandRange(0.4f, 3.5f); // (bodies side by side start out of step)
		float Lids = 0.f;
		if (At >= 0.f)
		{
			At += Dt;
			if (At < Close) Lids = Ease(At / Close);
			else if (At < Close + Shut) Lids = 1.f;
			else if (At < Close + Shut + Open) Lids = 1.f - Ease((At - Close - Shut) / Open);
			else
			{
				At = -1.f;
				// mostly a few seconds to the next; sometimes straight into a second one
				Wait = FMath::FRand() < 0.18f ? 0.1f : FMath::FRandRange(2.2f, 5.5f);
			}
		}
		else if ((Wait -= Dt) <= 0.f) At = 0.f;
		// (dev, photos of the shut eyes: -EFPTune=BlinkHold=1 holds the lids there)
		if (const float Hold = FEFPTuning::Get().BlinkHold; Hold > 0.f) Lids = FMath::Min(Hold, 1.f);
		if (FMath::IsNearlyEqual(Lids, Last, 1e-3f)) return;
		Last = Lids;
		static const FName Names[] = { TEXT("Eye_Blink"), TEXT("eyeBlinkLeft"), TEXT("eyeBlinkRight") };
		for (const FName& N : Names) Body->SetMorphTarget(N, Lids);
	}

private:
	static float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	float Wait = -1.f; // to the next blink
	float At = -1.f;   // into the blink going on (< 0: none)
	float Last = 0.f;
};
