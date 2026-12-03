// The game's sound effects, from what the project has (2026-11-18): Footsteps Volume 02's metal steps (the run on the
// flatcar's steel deck), Game Animation Sample's sneaker foley (copied to /Game/Audio/Foley/SoundWaves/Sneaker/Concrete:
// jump, land), Free Sounds Pack's explosions, rock impacts, whooshes and wind loop, Easy Shockwaves' shockwave hits,
// and the slash pack's wind, hit and slash cues. Each effect is a set of takes; a different take than last time is picked so
// repeats (footsteps) don't machine-gun. Played 2D: the camera always follows the trooper.

#pragma once

#include "CoreMinimal.h"

class USoundBase;

enum class EEFPSfx : uint8
{
	Step,      // a running footstep
	Jump,      // pushing off hard (the burst, the take-off)
	Land,      // coming down onto the feet
	Pop,       // the burst: "팡!"
	Rush,      // air rushing past at the take-off
	SonicBoom, // going into the attack from the glide
	KickHit,   // the kick connecting: the crack of the hit
	KickBoom,  // ... and the boom with it ("쾅!"; also the kick's shockwave on the ground)
	KickSub,   // ... and under them on a Perfect kick a low drop with a long tail (played pitched down)
	Whoosh,    // air torn past: going into a dive, into the attack
	Slash,     // the katana's cut
	Draw,      // taking up the katana while scouting (Free Sounds Pack: drawing a metal weapon)
	// Things breaking (2026-11-25, docs/타격감보고서.md 2순위), all Free Sounds Pack; the three breaks share BreakVoices.
	BreakGlass, // a glass block (no glass sound in the project: a metal shield hit, pitched up - a stand-in)
	BreakWood,  // a wooden block
	BreakStone, // a stone block
	Kill,       // a villain dying: a heavy body blow
	KillThud,   // ... and under it a low body thud (the punch pitched down; 2026-12-03, playtest: hits not heavy enough)
	Blast,      // a drum going off
	Collapse,   // a lot coming down at once: large debris, pitched down (AEFPStage)
	// Speed shockwaves (2026-11-25, the user asked for sound with them): Easy Shockwaves' hits, like the burst and the boom
	SpeedBreak, // the air breaking where the glide or the attack first gets past SpeedShockSpeed
	SpeedRing,  // each ring after it while it stays that fast (short, quiet, two voices)
	Num
};

namespace EFPSound
{
	/** Loads every take now (game start) and keeps them for the session, so the first play has no hitch. */
	FAPROJECT_API void Preload();
	/** Plays one take of Sfx (2D), Volume and Pitch multiplying the take's own. It starts at once and plays on through a
	 *  hitstop (a world pause). */
	FAPROJECT_API void Play(const UObject* WorldContext, EEFPSfx Sfx, float Volume = 1.f, float Pitch = 1.f);
	/** How many takes Sfx has (0: none found). */
	FAPROJECT_API int32 NumTakes(EEFPSfx Sfx);
	/** How many times Sfx was asked for since start (tests: audio is off headless). */
	FAPROJECT_API int32 PlayCount(EEFPSfx Sfx);
	/** The air rushing past in flight: a skydiving wind roar (2026-12-03, /Game/EFP/Audio/SW_FlightWind from
	 *  Tools/Audio/make_flight_sounds.py; the Free Sounds Pack's ambient wind loop if it's missing), played by the
	 *  trooper's own audio component. */
	FAPROJECT_API USoundBase* FlightWind();
	/** Loops of their own (2026-12-03, the user's sound list), all in /Game/EFP/Audio: the timing gauge's swinging tone
	 *  (SW_GaugeCharge), the train running (SW_TrainRunning), the island stages' sea (SW_SeaWaves, the user's recording). */
	/** (2026-12-03: SW_GaugeCharge is out; FEFPTuning::GaugeChargeSound names the gauge's sound, null when empty.) */
	FAPROJECT_API USoundBase* GaugeCharge();
	/** The cue going into the attack from the glide (FEFPTuning::AttackCueSound; null when empty). */
	FAPROJECT_API USoundBase* AttackCue();
	FAPROJECT_API USoundBase* TrainRunning();
	FAPROJECT_API USoundBase* SeaWaves();
}
