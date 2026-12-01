// Splits a block (or an earlier piece) into two AEFPBlockPieces along a world plane (spec: 카타나 - 자르기).

#pragma once

#include "CoreMinimal.h"
#include "Core/ConvexSlicer.h"

class AEFPDamageableBody;
class AEFPBlockPiece;

namespace EFPBodySlicer
{
	/** Blocks and pieces can be cut (targets and barrels are not: the blade goes through them). */
	FAPROJECT_API bool CanSlice(const AEFPDamageableBody* Body);

	/**
	 * Cuts Body along Plane (world, cm). The body leaves the world at once (no break: nothing is scored) and two
	 * pieces take its place with its velocity, material and durability left; both join the body's stage. Returns
	 * false, leaving the body alone, when the plane misses it or would only shave a sliver (under 3% of it) off.
	 */
	FAPROJECT_API bool Slice(AEFPDamageableBody* Body, const FEFPPlane& Plane, float GlowSeconds, float SlipSeconds,
		TArray<AEFPBlockPiece*>& OutPieces);
}
