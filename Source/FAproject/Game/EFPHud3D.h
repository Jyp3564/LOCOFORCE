// LGUI layers over the canvas HUD (2026-11-24, the user: the kick, the katana and the gauge want more detailed UI
// changes - with LGUI, "3D UI for Unreal Engine" from Fab, installed in the engine). The rest of the HUD (the chips,
// the map, the result) stays on the canvas (EFPHUD); these two own the moments of an attempt.
//
// AEFPReticleUI: a screen-space LGUI canvas over the middle of the screen, from the glide to the end of the attack.
//  - Kick: four arc brackets round the aim dot, grey, wide and slowly turning while a kick from here would land on
//    nothing (no red disc), closing in orange when it would. When the kick starts they punch out and leave the dot.
//    (The kick's power ring that followed - draining per body, blowing out at the shockwave - was taken out on
//    2026-11-24 at the user's word.) No yellow / green / red (the supports', grunts' and drums' colours).
//  - Katana: the cut's own diagonal through the aim (40° down, upper left to lower right), short and grey until a
//    charge would reach something cuttable, then long and sky blue with the blade's end ticks; under it a pip per cell
//    of the cut budget (3 / 4 / 5). Charging, a ring closes in on the reticle as the first cuttable thing ahead comes
//    into the blade's 14 m (the "when to click" tell the spec left open on 2026-11-21) and lands on the inner ring,
//    which lights, when a click would cut. On the cut the cells it used go dark (the white line it swung out across
//    the screen was deleted 2026-11-25 at the user's word: the cut's flash is the red streaks in the world).
// AEFPGaugeUI: a world-space canvas on LGUI's own renderer (drawn after the post process: the anime look leaves it
//  alone) - the gauge as an arc over the crouched trooper, facing the camera: grey to 0.7, yellow to 0.9, green to
//  the end, the zone under the marker swelling, the green one breathing, the marker with a short trail. At the second
//  Space it freezes, the zone it stopped in flashes, the arc blooms out and the grade word (PERFECT! / GOOD / OK,
//  English since 2026-11-24) rises over it (in place of the middle popup; drawn by the canvas HUD at the arc's place,
//  in the HUD's font).
// Both run on real time (the hitstop slows the world, not the UI) and hide with the HUD (photos) and the Esc menu.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPHud3D.generated.h"

class UUIItem;
class UUIProceduralRect;
class ULGUICanvas;
class ULGUICanvasScaler;
class AEFPGameMode;

UCLASS(NotPlaceable, Transient)
class FAPROJECT_API AEFPReticleUI : public AActor
{
	GENERATED_BODY()

public:
	AEFPReticleUI();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateKick(const class AEFPPlayer& P, double Now, float RDt);
	void UpdateKatana(const class AEFPPlayer& P, double Now, float RDt);

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UUIItem> Root;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<ULGUICanvas> Canvas;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<ULGUICanvasScaler> Scaler;

	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Dot;
	// Kick
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Brackets;
	// Katana
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> CutLine;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> CutTicks;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Pips;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> TargetRing;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> ApproachRing;
	UPROPERTY(Transient)

	bool bBuilt = false;
	bool bShown = true;
	double LastReal = -1.0;
	uint8 PrevState = 0;
	double DoneAt = -100.0;
	float Reach = 0.f;
	float Spin = 0.f;
	// kick
	double KickAt = -100.0;
	// katana
	double SlashAt = -100.0, ReachAt = -100.0;
	bool bWasInReach = false;
	bool bWhiffed = false;
	int32 Spent = 0;
	float Approach = 1.f;
};

UCLASS(NotPlaceable, Transient)
class FAPROJECT_API AEFPGaugeUI : public AActor
{
	GENERATED_BODY()

public:
	AEFPGaugeUI();
	virtual void Tick(float DeltaSeconds) override;
	/**
	 * The grade word over the arc after the judgement (the canvas HUD draws it there in its own font, in place of the
	 * middle popup): the point in the world, the word, its colour, size factor and alpha. False when none shows.
	 * (LGUI's SDF text over the variable Noto Sans KR face came out hollow, so the words stay on the canvas.)
	 */
	bool GetGradeWord(FVector& OutWorld, FString& OutText, FLinearColor& OutColor, float& OutScale, float& OutAlpha) const;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UUIItem> Root;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<ULGUICanvas> Canvas;

	UPROPERTY(Transient)
	TObjectPtr<UUIItem> ArcGroup;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Backing;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Zones;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Ticks;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Trail;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Marker;
	bool bBuilt = false;
	bool bShown = true;
	bool bWasGauge = false;
	double JudgeAt = -100.0;
	float LastValue = 0.f;
	float Motion = 1.f;
	uint8 Grade = 0;
	FTransform Frozen;
};

/**
 * The character's ability (E in the glide, once a stage) as 3D UI beside the body (the user, 2026-11-29, after an
 * action MMO's HUD: the curved bar hugging the character with its key caps stacked beside it; no images): a
 * world-space canvas on LGUI's own renderer that flies with the trooper, facing the camera.
 *  - An arc down the body's left side: full and breathing in the ability's colour while E would use it, running down
 *    while the ability works, an empty dark track once it is spent.
 *  - Outside the arc's middle a key cap (a rounded square on a short stem); the HUD writes "E" in it and the ability's
 *    name under it in its own font (GetLabels; LGUI's SDF text comes out hollow over the Korean face).
 * Only from the launch on (InFlight, and Watching while it still works): nothing while scouting, in the sortie or at
 * the gauge (the user: not during the launch's preparation).
 */
UCLASS(NotPlaceable, Transient)
class FAPROJECT_API AEFPAbilityUI : public AActor
{
	GENERATED_BODY()

public:
	AEFPAbilityUI();
	virtual void Tick(float DeltaSeconds) override;
	/** For the HUD's text: the key cap's middle and top edge and where the name goes under it (world), their colour
	 *  and alpha. False while nothing shows. */
	bool GetLabels(FVector& OutKey, FVector& OutKeyTop, FVector& OutName, FLinearColor& OutColor, float& OutAlpha) const;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UUIItem> Root;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<ULGUICanvas> Canvas;

	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Track;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Fill;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Ends;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUIProceduralRect>> Notches;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Stem;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Cap;
	UPROPERTY(Transient)
	TObjectPtr<UUIProceduralRect> Burst;
	bool bBuilt = false;
	bool bShown = true;
	FLinearColor LabelColor = FLinearColor::White;
	float LabelAlpha = 0.f;
	float Level = 1.f;
	double LastReal = -1.0;
};
