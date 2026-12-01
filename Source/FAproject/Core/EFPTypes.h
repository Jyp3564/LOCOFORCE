// 지구방위대: shared enums and unit conversion.
// Rules are written in the Unity spec's units (m, kg, s, N·s; Y up). Actors convert at the boundary
// with the helpers below: Unity (x, y, z) m -> Unreal (X = z, Y = x, Z = y) × 100 cm.

#pragma once

#include "CoreMinimal.h"
#include "EFPTypes.generated.h"

UENUM(BlueprintType)
enum class EGaugeGrade : uint8
{
	Normal = 0,
	Good = 1,
	Perfect = 2,
};

/** What a target is weak to (spec: 목표물, 폭발물, 링아웃). */
UENUM(BlueprintType)
enum class ETargetKind : uint8
{
	/** 졸개: anything kills it once. */
	Grunt,
	/** 장갑형: kick, katana, contact and shockwave do nothing; crushing, falls, blasts and ring-out only. */
	Armored,
	/** 노출형: like a grunt; a direct kick kill pays a bonus. */
	Exposed,
	/** 대형: two direct hits, a heavy chunk (impulse over 400) or a blast. */
	Big,
	/** 보스 약점: fixed; kicks, cuts, shockwaves and blasts only, no collision damage. */
	WeakPoint,
};

UENUM(BlueprintType)
enum class EBlockMaterial : uint8
{
	Glass,
	Wood,
	Stone,
};

/** Per-material block numbers (spec: 파괴 table). */
struct FEFPMaterialSpec
{
	float Durability;
	/** kg per m³. Block mass = volume × density. */
	float Density;
	/** Collision impulse (N·s) at or below which the block takes no damage. */
	float ImpulseThreshold;
	/** Katana cut budget one block of this material uses. */
	int32 CutCost;
	/** Debris chunk size relative to the block's smallest side. */
	float DebrisScale;
	FLinearColor Color;

	static const FEFPMaterialSpec& Get(EBlockMaterial M);
};

namespace EFP
{
	/** Unreal units per Unity metre. */
	constexpr double M = 100.0;

	/**
	 * Custom-depth stencil bit for a character (the trooper, a standing villain): the anime look draws those as
	 * characters (bolder lines, warm shade, rim). The low four bits stay the hidden-target kind (AEFPTarget::HiddenStencil).
	 */
	constexpr int32 CharacterStencil = 16;
	/**
	 * ...and for the playable characters (the one in play, the select screen's row), on top of CharacterStencil: the
	 * anime look leaves them out altogether - no cel shading, no flattening, no lines, no rim - and only puts its tone
	 * curve on them, so their faces show as made (the user, 2026-11-24). Villains keep the character treatment.
	 */
	constexpr int32 PlayerStencil = 32;
	/** ...and while the kick's 강화 glow is on, on the body that glows (M_EFP_BodyGlow blurs this outline outward). */
	constexpr int32 GlowStencil = 64;

	/** Unity position/velocity/impulse vector (m-based) -> Unreal (cm-based). */
	inline FVector ToUE(const FVector& U) { return FVector(U.Z * M, U.X * M, U.Y * M); }
	inline FVector ToUE(double X, double Y, double Z) { return FVector(Z * M, X * M, Y * M); }
	/** Unity size (m) -> scale of a 100 cm engine cube. */
	inline FVector SizeToScale(const FVector& U) { return FVector(U.Z, U.X, U.Y); }
	/** Unreal (cm-based) -> Unity (m-based). */
	inline FVector ToUnity(const FVector& E) { return FVector(E.Y / M, E.Z / M, E.X / M); }
}
