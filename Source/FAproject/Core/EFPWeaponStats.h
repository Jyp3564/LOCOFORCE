// What each weapon is like now (2026-11-26, the roguelike's 강화): the tuning's numbers raised by the weapon's level at
// the anvil, and the katana by RyuPerf's ability (EFPGrowth). The trooper carries one (AEFPPlayer::GetWeaponStats);
// the kick and the katana read their numbers from it.

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTypes.h"

struct FAPROJECT_API FEFPWeaponStats
{
	/** The kick's power before the gauge's multiplier (KickBasePower). */
	float KickPower = 100.f;
	float ShockRadius = 4.f; // m
	float KickRadius = 0.6f; // m
	/** How hard it shoves (what it can't break, what it breaks round): times the tuning's. */
	float KickPush = 1.f;
	/** How big its effects are drawn, apart from their reach (EFPGrowth::FxScale: +8 = 1). */
	float KickFx = 1.f;
	float KatanaFx = 1.f;
	float KatanaCutDepth = 6.f;    // m
	float KatanaBladeLength = 6.f; // m
	int32 KatanaCutBudget[3] = { 3, 4, 5 };
	/** The sword drawn this many times its size (RyuPerf's ability; its length and depth are in the numbers above). */
	float KatanaSize = 1.f;

	float KickPowerFor(EGaugeGrade G) const;
	int32 KatanaBudget(EGaugeGrade G) const { return KatanaCutBudget[FMath::Clamp((int32)G, 0, 2)]; }

	/** The weapons at these levels, the katana grown Grow times (1: not). */
	static FEFPWeaponStats Make(int32 KickLevel, int32 KatanaLevel, float Grow = 1.f);
	/** Level 0 and no growth: the tuning's own numbers. */
	static const FEFPWeaponStats& Base();
	/** The trooper's, if Owner is the trooper; else Base (the kick and katana components ask through this). */
	static const FEFPWeaponStats& Of(const class AActor* Owner);
};
