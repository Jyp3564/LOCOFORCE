// The ten stages as data (docs/스테이지배치.md: the v5 stacked layouts, 2026-11-21; the bosses are v2's). Coordinates
// stay in the spec's Unity space (m, Y up, the player comes from -Z by default) relative to the structure anchor; the
// stage builder converts them with EFP::ToUE.

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTypes.h"

/**
 * A look-only part hung on a block (2026-11-26: the island's ladders): no collision, no score, nothing to aim at - it
 * goes where its block goes and goes when it goes. Kept thin and close to what it hangs on, so a kick never seems to
 * pass through something solid.
 */
struct FEFPDressDef
{
	enum class EKind : uint8 { Ladder, Log };
	EKind Kind = EKind::Ladder;
	/** Both ends (spec m, off the block's centre): a ladder's foot and top, a log's ends. */
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	/** A ladder's width across, a log's thickness (m). */
	float Width = 0.5f;
};

struct FEFPBlockDef
{
	FString Name;
	EBlockMaterial Material = EBlockMaterial::Wood;
	FVector Center = FVector::ZeroVector;
	FVector Size = FVector::OneVector;
	/** A support the player is meant to hit (its fall brings the stage down): wears a hazard band. */
	bool bKey = false;
	/** Look-only parts hung on it (ladders). */
	TArray<FEFPDressDef> Dress;

	/** Kinematic mover: position = start + axis × amplitude × sin(2π(t / period + phase)). */
	bool bMover = false;
	FVector MoverAxis = FVector(1, 0, 0);
	float MoverAmplitude = 0.f;
	float MoverPeriod = 1.f;
	float MoverPhase = 0.f;
	/** A mover's name on the scout screen's phase bar ("가슴 장갑"). */
	FString MoverLabel;
	/**
	 * The boss's club guard (1-5's Demon Bull, 2026-11-25): not a block to break but the boss's own weapon, swung to
	 * and fro before its head. Unbreakable and uncuttable, it stops a kick dead; the boss moves it (AEFPBossClub). Its
	 * mover numbers keep their meaning: the offset is how far off the head the club passes, sideways (m).
	 */
	bool bBossClub = false;
};

/**
 * A bearing window (level design doc v2, 방위 설계): where a stage's standard solution or a Strike opens. Shown on
 * the scout minimap's rim. Bearings are the doc's: where the trooper comes in from, 0 = the default front (-Z),
 * 90 = +X, 180 = +Z, 270 = -X (the train's bearing yaw is 180 - this).
 */
struct FEFPBearingWindow
{
	float CenterDeg = 0.f;
	float HalfWidthDeg = 15.f;
	/** What opens there, short: "Strike", "함교". */
	FString Label;
	/** The standard solution needs it (an Ⓦ stage's window); else it only opens a Strike (an extra). Only the
	 *  standard ones count for the doc's 120° closed-stretch rule. */
	bool bStandard = true;

	bool Contains(float DocDeg) const
	{
		return FMath::Abs(FMath::FindDeltaAngleDegrees(CenterDeg, DocDeg)) <= HalfWidthDeg + 1e-3f;
	}
};

struct FEFPTargetDef
{
	FString Name;
	ETargetKind Kind = ETargetKind::Grunt;
	/** Feet position for capsule targets; the sphere centre for weak points. */
	FVector Position = FVector::ZeroVector;
	/** Weak points only. */
	float Radius = 1.1f;
	/** Weak points only: the blows it takes before it breaks (1-5's head: 2). */
	int32 Hits = 1;
	/** Weak points only: on the boss model, which carries it (its head) - placed by the boss, not by the stage. */
	bool bOnBoss = false;
	/** Weak points only: the boss's weapon (2026-11-26: 1-5's flail), carried on its haft where the bBossClub block is -
	 *  whatever strikes that block breaks this. */
	bool bBossWeapon = false;
};

/** A boss model standing in the stage (2026-11-25: 1-5's Demon Bull). */
enum class EEFPBossModel : uint8
{
	None,
	DemonBull,
};

struct FEFPExplosiveDef
{
	FString Name;
	FVector Center = FVector::ZeroVector;
};

/** Static, undamageable scenery inside the structure (Ground layer): ship hull, kaiju stand-in. */
struct FEFPStaticDef
{
	FString Name;
	FVector Center = FVector::ZeroVector;
	FVector Size = FVector::OneVector;
	FLinearColor Color = FLinearColor::Gray;
	bool bCollision = true;
};

/**
 * A sand island (spec m): flat FlatM round (X, Z), then a beach down into the sea BeachScale times as steep-and-short
 * as the big one's (1: AEFPStage::IslandHeightM's), its coast's wobble turned by Phase (rad).
 */
struct FEFPIslandDef
{
	float X = 0.f;
	float Z = 0.f;
	float FlatM = 30.f;
	float BeachScale = 1.f;
	float Phase = 0.f;
};

struct FEFPStageDef
{
	/** "1-1" .. "1-10". Also the save key. (Region 2, the harbour, 2-1..2-5, taken out 2026-12-03 at the user's word.) */
	FString Code;
	FString DisplayName;
	int32 Region = 1;
	bool bBoss = false;
	/**
	 * Attempts the intended solution takes (최소 기술 수): what the 24-bearing replay holds every
	 * bearing to. 1 unless set: only the bosses take 2.
	 */
	int32 MinMoves = 1;
	/** Paint a work-zone border on the quay around everything in the stage (no collision): frames what to aim at. */
	bool bZone = false;
	/** The sand islands it stands on (2026-12-03, the user: two middle-sized islands as well as the one big one); none:
	 *  the one big island round the anchor (AEFPStage::IslandFlatM). Each gets its own work zone. */
	TArray<FEFPIslandDef> Islands;
	/**
	 * The structure turns to face the train while scouting and holds still from the sortie on (1-5's kaiju, v2): its
	 * statics, weak points and movers turn about the anchor, so the chest is always towards the trooper.
	 */
	bool bFacesSortie = false;
	/** The boss model, its feet at BossAt (spec m), facing the default front (-Z); it carries the weak points marked
	 *  bOnBoss and moves the bBossClub block. */
	EEFPBossModel Boss = EEFPBossModel::None;
	FVector BossAt = FVector::ZeroVector;
	/** Bearing windows (the doc's Ⓦ / Strike windows); none = the same answer from every side. */
	TArray<FEFPBearingWindow> Windows;

	TArray<FEFPBlockDef> Blocks;
	TArray<FEFPTargetDef> Targets;
	TArray<FEFPExplosiveDef> Explosives;
	TArray<FEFPStaticDef> Statics;

	int32 ExposedCount() const;
};

/**
 * What a block is by its shape (spec size: x, y up, z), the same for its look (AEFPBlock) and for the framing the
 * stage works out round it.
 */
namespace EFPShape
{
	/** A deck, a floor, a slab: thinner than it is wide either way, and under 0.75 m. */
	inline bool IsFlat(const FVector& S) { return S.Y <= FMath::Min(S.X, S.Z) && S.Y < 0.75; }
	/** A post: slender and standing (short slender ones too: 1-3's hut posts are 0.4 × 1.8 m). */
	inline bool IsPost(const FVector& S)
	{
		return !IsFlat(S) && S.X < 1.1 && S.Z < 1.1 && (S.Y > 2.0 || S.Y >= 3.0 * FMath::Max(S.X, S.Z));
	}
	/** A beam: slender and lying (a girder across post tops). */
	inline bool IsBeam(const FVector& S)
	{
		const double Long = FMath::Max(S.X, S.Z), Across = FMath::Min(S.X, S.Z);
		return S.Y < 0.7 && Across < 0.7 && Long >= 3.0 * FMath::Max(Across, S.Y);
	}
}

/**
 * How a block sits in the structure, for its look (2026-11-26, the user: decks hung in the air with no post under
 * their planks - "말이 되는 구조"). Region 1's timber is drawn as a frame: a post gets knee braces up to what it
 * carries, a deck or slab its girders over the posts that carry it and joists across them under the planks.
 */
struct FEFPFraming
{
	/** A post: how far a knee brace reaches under what stands on it, by direction (+x, -x, +z, -z; spec m); 0: none. */
	float Brace[4] = { 0.f, 0.f, 0.f, 0.f };
	/** A deck or slab: its girders run along spec z (else along x)... */
	bool bGirdersAlongZ = false;
	/** ...over its posts, this far off its middle across them (spec m); none when it lies on beams (or on nothing). */
	TArray<float> Girders;
};

namespace EFPStages
{
	/** The framing of the stage's Index-th block, from what stands under and on it. */
	FAPROJECT_API FEFPFraming Framing(const FEFPStageDef& Stage, int32 Index);

	/** All ten stages in play order. */
	FAPROJECT_API const TArray<FEFPStageDef>& All();
	FAPROJECT_API int32 Num();
	FAPROJECT_API const FEFPStageDef& Get(int32 Index);
	/** The stage with this code ("1-1"), or null. */
	FAPROJECT_API const FEFPStageDef* Find(const FString& Code);
}
