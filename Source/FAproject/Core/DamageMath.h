// Pure damage and gauge rules (no engine objects), so automation tests cover them directly.

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTypes.h"

namespace EFPDamageMath
{
	/** Damage from a physics collision: (impulse − threshold) × scale, none at or below the threshold. */
	FAPROJECT_API float CollisionDamage(float Impulse, float Threshold, float Scale);

	/** Area damage falls off linearly from the centre to zero at the radius. */
	FAPROJECT_API float AreaDamage(float CenterDamage, float Distance, float Radius);

	struct FKickHit
	{
		bool bDestroyed;
		float PowerLeft;
		float DamageDealt;
	};

	/**
	 * A kick spends power equal to the body's remaining durability. Enough power destroys it and the kick keeps
	 * going with the rest; otherwise the body loses that much durability and the kick stops.
	 */
	FAPROJECT_API FKickHit ResolveKick(float Power, float RemainingDurability);

	/** Gauge value = distance into the zone ÷ zone length, clamped to 0..1. */
	FAPROJECT_API float GaugeValue(float DistanceIntoZone, float ZoneLength);

	/** The swinging gauge: up 0 -> 1 over Sweep seconds, back down over the next Sweep, and so on until pressed. */
	FAPROJECT_API float GaugePingPong(float Elapsed, float Sweep);

	/** ×Min at 0 m, ×1 at the neutral height, ×Max at the high one, straight lines between. */
	FAPROJECT_API float AltitudeMultiplier(float Altitude, float MinMult, float NeutralAltitude, float HighAltitude, float MaxMult);

	FAPROJECT_API EGaugeGrade GaugeGradeFor(float Value, float Good, float Perfect);
}
