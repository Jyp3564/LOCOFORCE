// One function for shockwaves and explosions: linear-falloff damage plus an outward impulse.

#pragma once

#include "CoreMinimal.h"

class UWorld;
class AEFPDamageableBody;

namespace EFPAreaDamage
{
	/**
	 * Damages every damageable body within RadiusM of CenterUE: CenterDamage at the centre falling to 0 at the
	 * radius, measured to the nearest point of the body's collision. Pushes physics bodies outward with
	 * ImpulseNs (N·s) falling off linearly. bBlast = explosion (gets past armour), false = kick shockwave.
	 */
	FAPROJECT_API void Apply(UWorld* World, const FVector& CenterUE, float RadiusM, float CenterDamage, float ImpulseNs,
		AEFPDamageableBody* Ignore = nullptr, bool bBlast = false);
}
