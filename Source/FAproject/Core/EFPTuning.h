// All gameplay numbers in one place, in the Unity spec's units (m, m/s, m/s², s, kg, N·s).
// Values are the Unity project's TuningConfig as of 2026-11-18 (docs/재현명세.md).

#pragma once

#include "CoreMinimal.h"
#include "Core/EFPTypes.h"

struct FEFPTuning
{
	// --- Ready & gauge ---
	float ReadyLeadIn = 0.4f;
	float GaugeSweepDuration = 0.9f;
	float RampSampleSpacing = 0.5f;

	// --- Burst (팡!) ---
	float BurstCameraLag = 0.35f;
	float BurstCatchupTime = 1.3f;
	float BurstFovPunch = 8.f;
	float BurstHitstop = 0.05f;
	float BurstTrailTime = 1.0f;
	// The burst pops the trooper off at this share of its launch speed, and the run builds it up from there (in
	// step with the distance run) to the full launch speed at the lip (the user, 11-18: "팡! 하고 튀어나가면서 속도가
	// 더 붙는"). Each foot coming down below this height (m over the feet) is a step (a footstep sound).
	float BurstStartSpeedRatio = 0.55f;
	float FootStepHeight = 0.18f;
	float GoodThreshold = 0.7f;
	float PerfectThreshold = 0.9f;
	float LaunchSpeeds[3] = { 26.f, 32.f, 38.f };
	float PowerMultipliers[3] = { 1.f, 1.25f, 1.5f };
	// (20 until 2026-12-03, playtest: "발사 각도가 너무 높음". The launch deck's lip leaves at the same angle:
	// AEFPLaunchRail::TakeoffDeg.)
	float LaunchPitch = 10.f;

	// --- Glide ---
	float GlideGravity = 3.4f;
	float MaxFallSpeed = 15.f;
	float MaxForwardSpeed = 45.f;
	float TurnRate = 60.f;
	// The dive (W). Until 2026-12-03 12 / 4 / 30, no climb cut, the body tipped 25° and the camera unmoved - playtest:
	// "기수 내리기 효과가 약함: 조작해도 체감이 거의 없음". Now W first kills what is left of the launch's climb
	// (DiveClimbCut m/s² more while still rising), falls harder and faster, gathers speed up to DiveMaxForwardSpeed
	// (eased back to MaxForwardSpeed at DiveForwardAcceleration once let go), tips the body DiveModelTilt°, and the
	// glide camera widens by DiveCamFov° and climbs DiveCamRise m over the body (the trooper drops away below the
	// reticle), easing in and out at DiveCamEase 1/s. The aim stays where the mouse put it.
	float DiveExtraGravity = 22.f;
	float DiveClimbCut = 30.f;
	float DiveForwardAcceleration = 10.f;
	float DiveMaxFallSpeed = 40.f;
	float DiveMaxForwardSpeed = 55.f;
	float DiveModelTilt = 45.f;
	float DiveCamFov = 10.f;
	float DiveCamRise = 1.5f;
	float DiveCamEase = 4.f;
	float FlareGravity = 1.5f;
	float FlareForwardDeceleration = 6.f;
	float MinForwardSpeed = 12.f;
	float FallSpeedRecovery = 20.f;
	float MaxModelTilt = 25.f;
	float BodyRadius = 0.4f;
	float BodyCenterHeight = 0.9f;
	float NoKickImpactPowerRatio = 0.2f;
	float OutOfBoundsDistance = 300.f;
	float OutOfBoundsMinY = -5.f;
	// After the attempt: whatever the trooper ended on (a spent kick in the air, a wall), it drops under gravity onto
	// what is below (ground, blocks, targets) and lands: the landing recovery, then standing.
	float AfterFallGravity = 9.8f;   // m/s²
	float AfterFallMaxSpeed = 30.f;  // m/s

	// --- Kick ---
	float KickSpeed = 60.f;
	// No range (2026-11-25, was 3 s / 180 m): the kick goes until it meets something or leaves the play area. This is
	// only a safety cap for one that never leaves (it ends quietly, UEFPKickComponent::Whiff).
	float KickMaxDuration = 20.f;
	float KickBasePower = 100.f;
	float KickRadius = 0.6f;
	float AltitudeMinMultiplier = 0.7f;
	float AltitudeNeutral = 40.f;
	float AltitudeHigh = 80.f;
	float AltitudeMaxMultiplier = 1.5f;
	float BreakPushRadius = 2.f;
	float BreakPushImpulse = 300.f;
	float ExplosiveKickCost = 1.f;
	float ShockRadius = 4.f;
	float ShockDamageRatio = 0.2f;
	float ShockImpulsePerPower = 30.f;
	float KickPushImpulsePerPower = 25.f;
	float KickPushMaxSpeed = 8.f;
	float RingOutHeight = -1.f;
	// Steering a dash (spec 돌진 중 미세 조향, 2026-11-21): once the kick or the katana's charge is under way, A / D turn
	// it left / right and W / S up / down (WASD, the user 2026-11-22: W up, S down), DashSteerRate deg/s while held
	// (eased in from 0 over the first DashSteerRampTime s of a press), at most DashSteerMaxYaw either side,
	// DashSteerMaxUp up and DashSteerMaxDown down from where it started; let go, it keeps the way it was turned. The
	// mouse stays out of it. A key already held when the dash starts (W from the dive, S from the flare) counts only
	// once it is pressed again. Speeds, sweeps and the kick's power are the same; each step turns first, then sweeps
	// along the new way. (Playtest: 4° if too weak, 2° if strong.)
	float DashSteerRate = 5.f;
	float DashSteerRampTime = 0.1f;
	float DashSteerMaxYaw = 3.f;
	float DashSteerMaxUp = 3.f;
	float DashSteerMaxDown = 3.f;

	// --- Flying train (spec: 발사대; proposed values) ---
	float TrainOrbitRadius = 210.3f; // train centreline from the structure anchor (268 in the spec; pulled in with the
	                                 // launch deck on the flatcar so its lip is still about 200 m out - 219.6 until the
	                                 // deck was centred on the car, 2026-11-19, which put the lip 9.3 m further back)
	float TrainStopTime = 0.6f;      // s: the train eases to a stop when the sortie is confirmed (the user, 11-18)
	float TrainAltitude = 79.5f;     // train centre above the anchor (72 in the spec; up 7.5 m so the launch deck on the
	                                 // flatcar has its lip at the spec's 79.8 m - 78.4 until the lip came 1.1 m lower, 2026-12-03)
	float TrainSpeed = 20.f;         // m/s, counter-clockwise seen from above (Unreal: the bearing yaw decreases)
	float TrainStartBearing = 180.f; // the spec's front (Unity -Z)

	// --- Trooper presentation (not gameplay; Tools/Anim/make_trooper_kick.py) ---
	/** The kick pose's straight leg, this far (deg) below the mesh's forward; the body is turned so it lies along the kick. */
	float KickPoseDrop = 55.f;
	/** The kick pose's right foot in mesh space (cm, mesh +Y forward), put at the front of the kick sphere. */
	FVector KickPoseFoot = FVector(-11.0, 41.0, 33.0);
	/** The SlashTrail ribbon the flight vapour's streaks were drawn with until 2026-11-27 (the user: "왜 여전히 기존 vfx" -
	 *  they are vapour wisps now, Vapor* below); only preloaded. */
	FString LegTrailSystem = TEXT("/Game/SlashTrail_SoftTofu/Niagara/Basic/NS_SlashTrail_Basic_Loop.NS_SlashTrail_Basic_Loop");
	// Out of the glide the flight vapour's mist comes from this far (m) behind the body centre, along the way it moves.
	float WakeBehind = 0.55f;
	// Going into the attack from the glide: one full turn about the attack line, and a sonic boom (Easy Shockwaves)
	float AttackSpinTime = 0.3f;
	FString SonicBoomSystem = TEXT("/Game/Vefects/Easy_Shockwaves_VFX/VFX/Shockwaves/Particles/VFX_Shockwave_01_White_1s.VFX_Shockwave_01_White_1s");
	FString SonicBoomDistortion = TEXT("/Game/Vefects/Easy_Shockwaves_VFX/VFX/Shockwaves_Distortion/Particles/VFX_Shockwave_Distortion_01_1s.VFX_Shockwave_Distortion_01_1s");
	float SonicBoomScale = 1.f;
	// Momentum by gauge grade (spec 킥 연출, 2026-11-21: the power is no longer written on screen - no "고공 강타"
	// popup, no height / power line - it shows in the air round the trooper instead). Two wind lines streaming off the
	// body from the burst to the end of the attack: thin and white at Normal, thicker in the weapon's colour at Good
	// and Perfect (kick orange, katana sky blue; never yellow, green or red: the supports', grunts' and drums'). Good
	// adds one shock ring at the burst; Perfect a sonic-boom ring (ring and haze) at the burst and at the attack's
	// start. Normal and Good start the attack with a puff of wind only. Everything grows with the altitude multiplier
	// now (×0.7..×1.5: higher, thicker). Playtest numbers.
	// (2026-11-24, the user: Good's 4 and Perfect's 6 lines and Perfect's air cone in front of the body are gone -
	// never asked for. Two lines at every grade.)
	// (2026-11-27, the user: the wind lines themselves are gone too - the flight vapour's streaks off the hands and feet
	// stand in their place, Vapor* below. The colours stay the HUD's.)
	FLinearColor KickColour = FLinearColor(1.f, 0.55f, 0.12f);  // the HUD's kick orange
	FLinearColor KatanaColour = FLinearColor(0.45f, 0.78f, 1.f); // the HUD's sky blue
	float LaunchRingScale = 0.7f;       // Good's shock ring at the burst
	// Speed you can see (2026-11-25, the user: "속도가 보이지 않지만 일정 속도에 도달하면 shockwaves"; in the glide and the
	// attack): once the body goes faster than SpeedShockSpeed, the sonic-boom ring and its haze break round it, and while
	// it stays that fast a smaller ring is left in the air every SpeedShockSpacing metres, square to the way it moves -
	// the camera flies through them. It drops out below SpeedShockSpeed x SpeedShockDropOut (no flicker about the line).
	// Glide: launch 26-38 m/s level, a dive (W) gets past 40; the attack (kick 60, charge 55) always does. White, every
	// grade; sized by the altitude multiplier like the rest of the momentum.
	// (2026-11-27, the user: the line brought far forward - it was 40, past every launch, so only a dive or the attack
	// broke it; at 24 every launch (26-38 m/s) is past it from the lip on.)
	float SpeedShockSpeed = 24.f;      // m/s
	float SpeedShockDropOut = 0.9f;
	// The deck's lamps light this far (m) ahead of the running trooper, a pair at a time (2026-11-27, the user).
	float RailLampLead = 1.5f;
	float SpeedShockSpacing = 12.f;    // m between rings
	float SpeedShockBreakScale = 1.5f; // the ring (and haze) where it first gets that fast
	float SpeedShockScale = 1.f;       // the rings after it
	// Each ring goes off this long (s, at the speed it is going) ahead of the body, so it is already spreading when the
	// body bursts through it and the camera after it. Off right at the body it was still a dot hidden behind the
	// character when the camera (glide 6 m, attack 3 m behind) passed it (2026-11-25 frame shots).
	// (2026-11-27, the user: right in front of the character instead - a fixed SpeedShockAhead metres before the body,
	// whatever the speed; the lead by time was 10-15 m out. SpeedShockLead stays as a knob, at 0.)
	float SpeedShockLead = 0.f;
	float SpeedShockAhead = 1.5f;      // m in front of the body centre
	// The ragdoll (2026-12-03, the user: gliding into something without attacking goes limp): thrown back off what it
	// hit at RagdollBounce x the flight speed and up at RagdollPop m/s, its bodies RagdollMassScale as heavy (light, so
	// it doesn't shove the structure about), colliding with the ground and the blocks only.
	float RagdollBounce = 0.1f;
	float RagdollMaxBack = 5.f;       // m/s: never thrown back harder than this (at 0.25 x 40 m/s she landed 15-20 m off)
	float RagdollPop = 3.f;
	float RagdollSpin = 4.f;           // rad/s tumble
	float RagdollMassScale = 0.15f;
	float RagdollRestSpeed = 0.6f;     // m/s: under this for 0.4 s it counts as landed
	// Their sound was taken out (the user, 2026-12-03); these two volumes are unused since.
	float SpeedBreakVolume = 0.9f;
	float SpeedRingVolume = 0.35f;
	// The sound pass (the user, 2026-12-03), loops in /Game/EFP/Audio (Tools/Audio/make_flight_sounds.py):
	// - the flight's wind (a skydiving roar, after a battle-royale drop): from the burst to the landing, its level
	//   following the speed (10 m/s quiet .. 50 m/s full), volume x FlightWindVolume, pitch FlightWindPitch[0..1]
	float FlightWindVolume = 1.5f;
	float FlightWindPitch[2] = { 0.85f, 1.25f };
	// - the timing gauge swinging after the first Space: a charged tone whose pitch rides the gauge (0 -> [0], full -> [1]).
	//   2026-12-03 the user: "게이지가 차오르고 하는 소리 제거", a sound from weloveindies.com in its place - our
	//   procedural SW_GaugeCharge is out; GaugeChargeSound names the new one (empty: the gauge is silent).
	FString GaugeChargeSound;
	//   (true: GaugeChargeSound loops under the swing with the pitch riding it; false: played once as the gauge starts)
	bool bGaugeChargeLoops = false;
	float GaugeHumVolume = 0.45f;
	float GaugeHumPitch[2] = { 0.75f, 1.7f };
	// - going into the attack from the glide (the left click; 2026-12-03 the user: "좌클릭 누를 때 다들 공격으로 전환한다는
	//   느낌의 소리", from weloveindies.com): a cue under the attack's own sounds, both weapons (empty: none yet)
	FString AttackCueSound;
	float AttackCueVolume = 0.8f;
	float AttackCuePitch = 1.f;
	// - the train running while it goes round (its own 3D sound at the train: loud on the deck, gone by the island);
	//   eased out as it stops to hover, pitch 0.85 .. 1 with its speed
	float TrainRunningVolume = 0.8f;
	float TrainRunningInnerM = 40.f;    // full volume within this, m
	float TrainRunningFalloffM = 260.f; // silent this much further out, m
	// - the island stages' sea (the user's recording): under everything once a stage is up, not on the title or select
	float SeaVolume = 0.55f;
	float SeaFadeTime = 1.5f;
	// Flight vapour (2026-11-27, the user, after a UE5 flight clip: youtube shorts 75V1zMo5CzM - "perfect일 때만", "빨리
	// 날 때 나오는 연출까지"). then "normal에선 제거, good에선 손, perfect에선 손,발" and "활공 중과 똑같이 ... 기존에 있던
	// 효과 제거"). At speed (the burst, the glide, the attack), in place of the two wind lines: a thin white streak off
	// each hand at Good, each hand and foot at Perfect, none at Normal; at Perfect only, and the faster it goes (VaporSpeedMin..Full, m/s) a white mist streaming back from behind the
	// legs (M_EFP_Vapor puffs, Tools/FX/make_vapor.py) and more motion blur on the world going by.
	// The streaks (11-27 later, the user: "공기 마찰 효과로 해 달라고 했는데 손, 발이 왜 여전히 기존 vfx" - the old ribbon
	// is gone): vapour wisps - M_EFP_Vapor puffs left in the air along each hand's / foot's path, VaporLineWidth cm
	// new, VaporWispGrow cm when they go, thinning out as they spread - a soft white trail like the clip's. They fade
	// out VaporWispNear..Far m short of the camera so none blooms over the screen.
	float VaporLineWidth = 10.f;      // cm across, new
	float VaporLineLifetime = 0.14f;  // s (at 35 m/s: 5 m - shorter than the glide camera's 6 m behind)
	float VaporLineAttackLifetime = 0.05f; // s in the attack (60 m/s: 3 m, the camera's distance there)
	float VaporWispGrow = 45.f;       // cm across, at the end
	float VaporWispSpacing = 0.25f;   // m between puffs along a limb's path
	float VaporWispOpacity = 0.45f;
	float VaporWispNear = 1.5f;       // m from the camera: gone
	float VaporWispFar = 3.5f;        // m from the camera: whole
	// Over the bright sea white alone sank in (the user: "바다에서는 안 보임"): the vapour's rim and underside are shaded
	// VaporShade of the way to dark (0 = all white), so it reads by contrast over the sea and by its white over land.
	float VaporShade = 0.75f;
	float VaporSpeedMin = 40.f;        // (the shockwaves' line, SpeedShockSpeed: a Perfect launch is 38, a dive gets past it)
	float VaporSpeedFull = 46.f;
	float VaporMistRate = 45.f;       // puffs a second at full
	float VaporMistLife = 0.3f;       // s
	float VaporMistSize = 0.3f;       // m across, new
	float VaporMistGrow = 1.0f;       // m across, at the end
	float VaporMistDrift = 5.f;       // m/s it falls behind the feet
	float VaporMistSpread = 0.3f;     // m off the line by the end
	float VaporMistOpacity = 0.55f;
	float VaporMistBrightness = 3.5f; // (1 came out a dim lavender past the anime look: 2026-11-27 shots)
	float VaporBlurAmount = 1.f;      // motion blur at full (the engine's own: 0.5)
	float VaporBlurMax = 12.f;        // its longest smear, % of the screen (the engine's own: 5)
	FString AttackPuffSystem = TEXT("/Game/SlashTrail_SoftTofu/Niagara/Wind/NS_Hit_Wind_Once.NS_Hit_Wind_Once");
	// Its own colour (User.Color, a Vector3, HDR - the pack's blue), kept at 강화 +0.
	FLinearColor AttackPuffColour = FLinearColor(1.405f, 2.864f, 7.543f);
	// The attack effects' point colours in the weapon's 강화 colours (the user, 2026-11-27: "공격 이펙트 색을 강화 색상에
	// 맞춰서 ... 각 공격 이펙트마다 포인트 색상"): from +1 the katana's cut streaks (KatanaTrailTint), its hit burst and flare
	// (KatanaHitTint) and the kick's attack-start wind (AttackPuffColour) take the level's colour (AuraColour1/2) at
	// their own brightness (the brightest channel kept). At +0 their own colours. A level's second colour goes where an
	// effect has a second place (the katana's second streak); a one-colour effect takes AttackColourSingle's (0 the
	// first, 1 the second, 2 the two mixed half and half - the user has not said). White parts (sonic boom, speed
	// rings, impact frame, the blade's swing trail) stay white. At +0 their own colours (the user, 11-27: 원래 색 그대로).
	// HudLevelColours (the user has not said; shown as candidates): 0 the HUD keeps its weapon colours (kick orange,
	// katana sky blue); 1 the aim marks (kick brackets, katana cut line and rings) in the level's colour; 2 those and
	// the weapon chip by the gauge too. Menus (result, upgrade panel) keep theirs either way.
	bool bAttackLevelColours = true;
	int32 AttackColourSingle = 0; // (the user, 11-27: "첫 색을 이용")
	int32 HudLevelColours = 0;
	float AttackPuffScale = 1.f;
	// Where the kick's shockwave goes off: an Easy Impact Frames hit - the camera-facing white streak flash. 02-10 go
	// off at once, play 1.5 s once and clean up after themselves (01 runs on and on; measured 2026-11-18).
	FString KickBlastSystem = TEXT("/Game/Vefects/Easy_Impact_Frames/VFX/Frames/Particles/NS_Impact_Frame_Advanced_02_Always.NS_Impact_Frame_Advanced_02_Always");
	float KickBlastScale = 1.f;
	// The same impact frame where the kick first meets a body, by the grade [Normal, Good, Perfect] (2026-11-25,
	// docs/타격감보고서.md 4순위: the hit itself had no effect, the burst's rings outshone it). 0 = none: Normal's hit
	// stays plain so the better grades stand out. (The world is paused for the hitstop then, and Niagara doesn't run
	// paused: it plays out as the world goes on, as the end shockwave's always has.)
	float KickHitBlastScale[3] = { 0.f, 1.f, 1.5f };
	/** Somersault off the lip before the glide pose (s). */
	float TakeoffFlipTime = 0.4f;
	/** Share of the head-down dive clip (W) and the upright clip (S) mixed into the glide pose at full input. */
	float GlidePoseDiveShare = 0.2f;
	float GlidePoseFlareShare = 0.35f;

	// --- Katana ---
	float KatanaRange = 14.f;
	float KatanaBladeLength = 6.f;
	float KatanaCutDepth = 6.f;
	int32 KatanaCutBudget[3] = { 3, 4, 5 };
	float KatanaCutAngle = 40.f;
	float KatanaProbeRadius = 0.25f;
	float KatanaChargeSpeed = 55.f;
	// The charge runs until it meets something (no time limit since 11-18: a 3 s / 165 m limit ran out short of the
	// structure when it was started early in the glide). The cut line looks this far ahead.
	float KatanaPreviewRange = 300.f;
	float KatanaDashSpeed = 28.f;
	float KatanaDashTime = 0.3f;
	float KatanaHitstop = 0.12f;
	float KatanaSlideSpeed = 1.5f;
	float KatanaGlowTime = 1.2f;
	float KatanaSlipTime = 2.5f;
	// The cut's look (2026-11-24, after the user's reference clip, youtube.com/watch?v=lyw1J70nSLo: thin bright swept
	// streaks): the SlashTrail pack's sword trail (the full pack from the user's NobleThief project, copied to
	// /Game/Assets/VFX/SlashTrail_SoftTofu) carried along the cut line - from one end of the 6 m line (run TrailOvershoot
	// of it past each end) to the other in TrailSweepTime (s), bowing TrailBulge (m) out the way the swing goes -
	// TrailCount of them TrailGap (m) apart across the line, each TrailWidth wide and living TrailLife (s); and the
	// pack's matching hit burst at the cut when it meets something. -EFPSlashTrails=Mystic,LightSaber,... (dev) swaps
	// the pack's style per cut.
	// (Looked at 2026-11-24 on the rail, -EFPSlashTest: Basic and Lightning draw one clean thin line down the cut, Mystic
	// is magenta. The hits: Basic a small clean flash; LightSaber's and Mystic's a long flare line through the cut at no
	// angle of the cut's own (a beam across the screen up close), Lightning's a bolt straight up. Tinted - TrailTint /
	// HitTint, HDR, alpha 0 keeps the pack's own colour - first the reference's violet-white, then red: the user liked
	// the streaks and wanted them red, 2026-11-24.)
	FString KatanaTrailSystem = TEXT("/Game/Assets/VFX/SlashTrail_SoftTofu/Niagara/Basic/NS_SlashTrail_Basic.NS_SlashTrail_Basic");
	FString KatanaHitSystem = TEXT("/Game/Assets/VFX/SlashTrail_SoftTofu/Niagara/Basic/NS_Hit_Basic_Once.NS_Hit_Basic_Once");
	FLinearColor KatanaTrailTint = FLinearColor(3.f, 0.1f, 0.06f, 1.f);
	FLinearColor KatanaHitTint = FLinearColor(2.5f, 0.12f, 0.06f, 1.f);
	int32 KatanaTrailCount = 2;
	float KatanaTrailGap = 0.25f;
	float KatanaTrailWidth = 20.f; // (60 stood as a plank of light across the screen from the cameras 3-4 m off)
	float KatanaTrailLife = 0.2f;
	float KatanaTrailSweepTime = 0.1f; // (the swing clips' blade takes about this long through the front)
	float KatanaTrailOvershoot = 0.15f;
	float KatanaTrailBulge = 0.5f;
	float KatanaTrailSword = 60.f; // cm: the trail's blade (its SwordLength) - the stroke's thickness from behind
	int32 KatanaTrailBlade = 1;    // the blade laid across the cut line (1) or along the way the cut went (0)
	float KatanaHitScale = 0.3f; // (at 1 the pack's burst fills the attack camera, 3 m behind the trooper)
	// The burst's flare: the short red line through the cut (frame shots 2026-11-25: gone with the burst off, there with
	// the streaks off; User.Size_Flare 8 × 900 cm in the pack). The user wants it to slice the screen: ScreenLength ×
	// the cut's distance from the camera long, ScreenWidth × it thick (0 = the pack's size).
	float KatanaHitFlareScreenLength = 3.f;
	float KatanaHitFlareScreenWidth = 0.04f;
	float KatanaHitCameraOffset = 0.f;
	// The look before it (MixedVFX's sword-slash streaks on a procedural crescent face-on to the camera, ends on the cut
	// line's ends, bowing Bulge (m) and Width (m) thick, drawn on in SweepTime (s) and gone FadeTime (s) later, with
	// MixedVFX's Lightning hit burst): kept, off.
	bool bKatanaCrescent = false;
	float KatanaSlashBulge = 0.8f;
	float KatanaSlashWidth = 0.55f;
	float KatanaSlashSweepTime = 0.08f;
	float KatanaSlashFadeTime = 0.3f;
	// The cut's weight (2026-11-24, the user, after seeing the staged camera below: keep the camera as it is, and let the
	// cut go slow for a moment). A cut that meets something, with the player's camera on (bDriveCamera - tests and
	// replays keep the bare KatanaHitstop), lifts that hitstop and runs the world at SlowScale for SlowTime (real s),
	// the trails drawing in game time so they sweep slowly with it; the shake (ReleaseShake) and a low thud with the
	// cut (ImpactVolume, ImpactPitch). (The slow motion shrinks the physics step with it, as the last kill's does.)
	// The swordsman's flight (2026-11-24): the dash pose throughout, its start off the lip and again every this many s.
	float KatanaFlightDashEvery = 3.f;
	// The blade's trail (the user, 2026-11-24: "only while the blade swings" - the cut's swing and its play-out): the
	// strip the blade sweeps from SwingTrailFromX cm along it to its tip (the katana mesh's tip is BladeTipX cm out
	// along its +X), the last SwingTrailLife s (game) of it, drawn with M_KatanaSwingTrail (Tools/Weapons/
	// make_swing_trail_material.py) on a mesh fixed to the body. (A day of the SlashTrail pack's ribbon on the tip in the
	// world, in the run and flight too, before: in the lunge it stood up the screen as a beam.)
	float KatanaBladeTipX = 108.f;
	float KatanaSwingTrailFromX = 15.f;
	float KatanaSwingTrailLife = 0.12f;
	FLinearColor KatanaSwingTrailColor = FLinearColor(1.f, 0.9f, 0.9f, 1.f);
	float KatanaSwingTrailIntensity = 3.f;
	float KatanaSwingTrailOpacity = 1.8f; // (0.9 barely showed on the sky and sand; 3 stood as a solid white flag)
	float KatanaSlowScale = 0.3f;
	float KatanaSlowTime = 0.45f;
	// Where the swing clips start (s), so the blade comes down with the cut (measured blade-tip speed: End_01 slashes
	// 0.05-0.2 s in, Air combo 06_04 0.18-0.33 s): a moment before the blade's fastest, the trail sweeping with it.
	// The grip's place: this share of the way from the hand bone to the knuckles (pinky_01 / index_01 midpoint).
	float KatanaGripAlongPalm = 0.6f;
	float KatanaEndStrikeAt = 0.09f;
	float KatanaComboStrikeAt = 0.21f;
	// The cut staged with its own camera (2026-11-24, the same reference: a finisher cut into beats, each with its own
	// camera locked on the target, blended) - off since the user asked for the camera to stay put (bKatanaCutCamera).
	// Presentation only: the cut is made on contact exactly as before, so physics and every replay are unchanged.
	//  hold    - the world stays frozen HoldTime (real s) from the cut, the trooper still drawn back; the camera cuts in
	//            (CamInTime) to a low angle off the sword arm's side - CamSide out, CamBack behind the trooper, CamUp
	//            above him (both farther the farther off the cut is: CamSpread of the gap) - locked on the stretch
	//            between him and the cut (CamFocus of the way along), creeping CamPush of the way closer;
	//  release - the swing: the trail, the hit burst, the shake (ReleaseShake) and a low thud with the cut
	//            (ImpactVolume, ImpactPitch); the camera whips round in CamWhipTime to a follow-through angle over the
	//            trooper's shoulder (FollowBack behind, FollowUp over, FollowSide out on the hold's side - off the line
	//            he lunges down, which the attack camera rides straight through the cut and its burst) as the pieces
	//            start to slide; it stays there, turning to keep him and the cut in view, until the lunge is over.
	bool bKatanaCutCamera = false;
	float KatanaHoldTime = 0.32f;
	float KatanaCamInTime = 0.06f;
	float KatanaCamWhipTime = 0.18f;
	float KatanaCamSide = 3.8f;
	float KatanaCamBack = 1.6f;
	float KatanaCamUp = -0.3f;
	float KatanaCamSpread = 0.5f;
	float KatanaCamFocus = 0.45f;
	float KatanaCamFov = 55.f;
	float KatanaCamPush = 0.18f;
	float KatanaFollowBack = 4.f;
	float KatanaFollowUp = 2.4f;
	float KatanaFollowSide = 2.2f;
	float KatanaFollowFov = 70.f;
	// The cut's shake (2026-11-25, the user: "간결하게 검격에 맞춰서 하나"): no trauma shake (ReleaseShake 0; 1.2 smeared
	// the screen with motion blur for most of a second), one push of the view along the stroke instead - the picture
	// moving the way the blade goes on the screen (down the cut line, upper left to lower right), out and back once
	// (half a sine) over SnapTime game s (the trails' sweep, so it stretches with the cut's slow motion), at most
	// SnapTurn deg; with a rumble.
	// (2.5° until the streaks were made to slice the screen, 2026-11-25; the user then: "카메라 쉐이크 크게 한번".)
	float KatanaReleaseShake = 0.f;
	float KatanaSnapTurn = 7.f;
	float KatanaSnapTime = 0.1f;
	// The cut's thud (the kick's crack, pitched down) and under it the kick's low layer (KickSub at KickSubPitch) -
	// 0.7 / 0.75 and no low layer until 2026-12-03 (playtest: hits not heavy enough).
	float KatanaImpactVolume = 0.9f;
	float KatanaImpactPitch = 0.65f;
	float KatanaImpactSubVolume = 0.7f;

	// --- Damage ---
	float CollisionDamageScale = 0.1f;
	float DamageGracePeriod = 0.5f;
	int32 ImpactWindowSteps = 3;
	float ImpactStartEpsilon = 0.5f;
	float ImpactMinSpeed = 1.f;

	// --- Targets ---
	float TargetDurability = 10.f;
	float TargetMass = 30.f;
	float TargetImpulseThreshold = 40.f;
	float TargetAngularDamping = 3.f;
	float BigTargetDurability = 30.f;
	float BigTargetMass = 120.f;
	float BigTargetImpulseThreshold = 400.f;
	float WeakPointDurability = 50.f;
	// (A boss's weak points' look - the Melee Weapon Aura VFX pack's overlay and sparks on its head and weapon, 2026-11-26 -
	// is edited in the Blueprint the stage spawns: /Game/EFP/Boss/BP_EFP_DemonBull, AEFPBoss's "EFP|Aura" properties.)
	// A beaten villain goes down as a ragdoll, and how depends on what beat it (2026-11-19, the user; EFPTarget):
	//  - a fall (no hit to fly from): it slumps where it is, keeping the way it was going (every fall death used to fly
	//    off the same way, +X);
	//  - crushed (something came down on it): it goes down under it holding up the guard it raised;
	//  - struck straight on (the kick, a flying block): thrown along the blow, the struck part flung far back first;
	//  - blown (a blast, the kick's shockwave): thrown along the blast.
	// Thrown ones fly at RagdollLaunchSpeed (m/s) plus RagdollLaunchUp, spinning RagdollSpinDeg (deg/s).
	// A fall always kills (the layout rule "낙하는 확실히 죽는다"; 2026-11-19, the user's 1-2 screenshots): one that
	// comes to a stop FallDeathDrop m or more below where it stood - its vertical speed under FallDeathLandSpeed m/s,
	// so on landing, not in mid-fall - is beaten (limp), however gently it rode the structure down.
	float FallDeathDrop = 1.5f;
	float FallDeathLandSpeed = 1.f;
	float RagdollLaunchSpeed = 16.f;
	float RagdollLaunchUp = 7.f;
	float RagdollSpinDeg = 90.f;
	float RagdollLifetime = 2.5f;
	// Struck: the struck body part takes the blow's full speed plus StruckWhipSpeed (m/s) more along it, the rest of the
	// body StruckBodyShare of the blow's speed (it is dragged after the struck part), and the body drives itself into the
	// struck pose (Physics Control "muscles" toward EFPVillainAnimInstance's struck layer) at MuscleStrength (Hz),
	// held MuscleHold (s) then let go over MuscleFade (s); crushed it holds its guard the same way; a fall's slump only
	// keeps LimpMuscle of that for a moment. The struck part's own joint is loose (StruckJointLoose of the strength).
	float StruckWhipSpeed = 9.f;
	float StruckBodyShare = 0.45f;
	float MuscleStrength = 9.f;
	float MuscleHold = 0.25f;
	float MuscleFade = 0.55f;
	float LimpMuscle = 0.3f;
	float StruckJointLoose = 0.25f;
	// The body on the ground is pushed about by the blocks round it (kinematic copies on the Crusher channel that only
	// ragdolls touch: the blocks never feel the body) within CrusherRange m; it climbs out of them at most
	// RagdollDepenetration m/s.
	float CrusherRange = 4.f;
	float RagdollDepenetration = 1.5f;
	// Seeing it coming (alive): something that will reach it within BraceLead s (falling things on their arc, the kick on
	// its line) and at least BraceMinSpeed m/s makes it look and raise its guard after a reaction of BraceReaction s;
	// the guard is up in BraceRise s, the head on it in BraceLookRise s; with nothing coming for BraceRelax s it lets go.
	float BraceLead = 0.75f;
	float BraceMinSpeed = 2.5f;
	float BraceReaction = 0.1f;
	float BraceRise = 0.22f;
	float BraceLookRise = 0.09f;
	float BraceRelax = 0.6f;
	// The vanish (all deaths alike, the user 11-19: "vertex collapse"): after RagdollLifetime the body pours into a
	// point at its middle (Vefects' MF_Vefects_Vertex_Collapse, wired into the villains' materials by
	// Tools/Env/add_vertex_collapse.py): the collapse sphere grows to CollapseReach x the body's bounds over
	// CollapseTime s (CollapseHardness: its edge); the swirl turns CollapseSwirl; the edge glows CollapseGlowColor at
	// CollapseGlow (0: none).
	float CollapseTime = 0.85f;
	float CollapseReach = 1.9f; // (the sphere's full-pull core is (1 - hardness) of it: this takes in the whole body)
	float CollapseHardness = 0.45f;
	float CollapseSwirl = 0.6f;
	FLinearColor CollapseGlowColor = FLinearColor(0.32f, 0.36f, 0.42f);
	float CollapseGlow = 0.f;
	// A living villain jolted but not beaten (shoved, a near blast, a short drop) stumbles and rights itself, so it never
	// looks beaten while it isn't (2026-11-19, the user). Its body tips the way it was jolted - StaggerPerSpeed degrees
	// per m/s of sudden change in its speed, at most StaggerMaxDeg - and springs back (StaggerFrequency Hz, damping ratio
	// StaggerDamping); changes under StaggerMinJolt m/s in a step don't count. And if its capsule really tips over (over
	// RightAboveDeg) and comes to rest (under RightAtRestSpeed m/s) for RightAfter s, it gets back up in RightTime s.
	// (Its physics is left free: a capsule held upright slid much further when shoved, and changed the stages.)
	float RightAboveDeg = 15.f;
	float RightAtRestSpeed = 0.6f;
	float RightAfter = 1.f;
	float RightTime = 0.7f;
	float StaggerPerSpeed = 9.f;
	float StaggerMaxDeg = 34.f;
	float StaggerFrequency = 1.4f;
	float StaggerDamping = 0.42f;
	float StaggerMinJolt = 0.8f;

	// --- Explosive ---
	float ExplosiveMass = 20.f;
	float ExplosiveImpulseTrigger = 30.f;
	float ExplosiveDelay = 0.1f;
	float ExplosiveRadius = 5.f;
	float ExplosiveCenterDamage = 100.f;
	float ExplosiveImpulse = 2000.f;

	// --- Settle ---
	float SettleSpeed = 0.2f;
	float SettleHoldTime = 1.f;
	float SettleTimeout = 5.f;

	// --- Stage ---
	int32 SoloAttempts = 3;
	// (Stars, the score and the records are gone since the roguelike rules, 2026-11-26: coins instead, below.)

	// --- The run's growth (the user's 기획서, 2026-11-26; every number here is a first draft, to be tuned) ---
	// Coins, paid out when a stage is cleared (EFPGrowth): the clear's base, each kill (× the attempt's gauge
	// multiplier, PowerMultipliers, rounded half up), an exposed one killed by a direct blow on top, and each sortie
	// left. Blocks pay nothing. Kills by kind: Grunt, Armored, Exposed, Big, WeakPoint (ETargetKind's order).
	int32 ClearCoins = 30;
	int32 KillCoins[5] = { 5, 8, 5, 15, 30 };
	int32 ExposedDirectCoins = 10;
	int32 AttemptLeftCoins = 20;
	// The anvil's 강화: ten levels per weapon. +0 is the game as tuned (the stages' keys are set to it: two wood posts
	// 80, the bosses' weak points 50, the katana's three posts 3 cells). What a level grows is the weapon's nature (the
	// user, 2026-11-27: "무기적 특성을 살려야해" - the kick strikes wide and shoves, the katana cuts anything but
	// narrowly), each level x these (the planning session's numbers, 11-27):
	//  - kick: power (KickBasePower) +5% (+10: 150), shockwave (ShockRadius) +5% (4 -> 6 m), push (the shove of what it
	//    can't break, the push round what it breaks; the shockwave's push follows its power) +5%, contact (KickRadius)
	//    +2% (0.6 -> 0.72 m);
	//  - katana: cut depth (KatanaCutDepth) +5% (6 -> 9 m), blade (KatanaBladeLength) +2% (6 -> 7.2 m), and its cut
	//    budget one more at each of KatanaBudgetLevels (3/4/5 -> 6/7/8).
	// The step to level L+1 is UpgradeChance[L] (일반 강화; a failure costs the coins and drops a level), UpgradeCost[L]
	// coins, or UpgradeSureCost[L] for 확정 강화, which always takes.
	int32 UpgradeMaxLevel = 10;
	float UpgradePowerPerLevel = 0.05f;
	float UpgradeShockPerLevel = 0.05f;
	float UpgradePushPerLevel = 0.05f;
	float UpgradeContactPerLevel = 0.02f;
	float UpgradeDepthPerLevel = 0.05f;
	float UpgradeBladePerLevel = 0.02f;
	int32 KatanaBudgetLevels[3] = { 3, 6, 9 };
	// What the attack effects look like apart from their reach (the user, 11-27: "지금의 이펙트 굵기를 8 정도로"): the
	// kick's dash streak and wind, its impact frame, the katana's flash, streaks' thickness and hit burst are drawn
	// (1 + UpgradeFxPerLevel x L) / (1 + UpgradeFxPerLevel x UpgradeFxRefLevel) as big - +0 0.76, +8 as now, +10 1.06.
	// What shows a reach (the kick's aim mark, the cut line's length) follows the reach itself.
	float UpgradeFxPerLevel = 0.04f;
	float UpgradeFxRefLevel = 8.f;
	// (Much harder, the user, 2026-12-01; before: 100 100 95 90 85 80 70 60 50 40 %.)
	float UpgradeChance[10] = { 1.f, 0.8f, 0.65f, 0.5f, 0.4f, 0.3f, 0.22f, 0.15f, 0.1f, 0.05f };
	int32 UpgradeCost[10] = { 20, 25, 30, 40, 50, 60, 75, 90, 110, 130 };
	// 확정 강화, priced against what a run can earn (the user, 2026-12-01: "저렇게 벌 수가 없을 것 같거든").
	// What a run earns before its last 강화 (the four clears 1-1 .. 1-4; 1-5 ends the run, its coins buy nothing):
	//   a clear 30 + kills (grunt 5, armoured 8, exposed 5 +10 direct, big 15; x1 / 1.25 / 1.5 by the gauge) + 20 a sortie left
	//   1-1 4 grunts, 1-2 4 grunts + 1 exposed, 1-3 1 armoured + 5 grunts, 1-4 1 big + 4 grunts (1-3 and 1-4 take two
	//   sorties at the least: their front and back towers)
	//   on the last sortie, Normal: 50 + 55 + 63 + 65 = 233;  one sortie left, Normal: 70 + 75 + 83 + 85 = 313;
	//   in the fewest sorties, Perfect, the exposed one struck: 100 + 125 + 102 + 105 = 432.
	// The fair price of a step is what it costs on average by chance, a failure dropping a level that then has to be
	// bought again: E[L] = (Cost[L] + (1 - p) E[L-1]) / p = 20, 36, 66, 146, 344, 1002, 3892, ... - from +5 on more than
	// a run earns. So: +1 .. +4 at the fair price x1.1 (as the old table was: 20 25 35 55 75 100 160 270 515 1130 for
	// the old chances), and from +5 a ramp up to 430, everything a perfect run holds. By 확정 alone the worst run buys
	// +3 (130), the usual one +4 (290), and nobody +5 (510): higher takes luck on the cheap steps first.
	int32 UpgradeSureCost[10] = { 20, 40, 70, 160, 220, 270, 320, 360, 400, 430 };
	// A kick breaks stone only with this much power left when it reaches it (the user, 11-27: "킥 위력이 어느정도 되면
	// 그땐 돌을 부술 수 있게" - damage decides, not a ban): 240 is past any kick at +0 (100 x Perfect 1.5 x the highest
	// altitude 1.5 = 225); a high Perfect one does it from +2, a high Good one from +6. Short of it the kick stops and
	// shoves, as on anything it can't break. Its shockwave meets stone the same way. Falls, crushing and blasts still
	// break stone at its own durability (90), so the stages fall as they did.
	float KickStoneDurability = 240.f;	// The character abilities (E in the glide, once a stage). Grandma: everything at AbilitySlowScale for
	// AbilitySlowTime real s (+ AbilitySlowPerLevel each ability level), still steered. RyuPerf (무대 류): every weapon
	// but the kick AbilityGrowScale times as big (+ AbilityGrowPerLevel a level) to the end of that sortie.
	float AbilitySlowScale = 0.3f;
	float AbilitySlowTime = 2.5f;
	float AbilitySlowPerLevel = 0.5f;
	// ...on screen (M_EFP_SlowTime, the user's reference): negative + blur spreading out from her over SlowFxIntro s, then
	// darker and duller with drifting wavy lines (fading in over SlowFxSettle s), and the start backwards over its last
	// SlowFxOutro s.
	float SlowFxIntro = 0.6f;
	float SlowFxSettle = 0.25f;
	float SlowFxOutro = 0.6f;
	float AbilityGrowScale = 1.5f;
	float AbilityGrowPerLevel = 0.25f;
	// The 강화 aura (the user, 2026-11-26, on the new Melee Weapon Aura pack /Game/MeleeWeaponAura_VFX): each level's
	// system whole, as the pack made it, worn by the weapon (UEFPWeaponAura). AuraSystem[i] is level i+1's ("" = none
	// yet: the odd levels wait for the user's word), in the colours AuraColour1/2[i] (the user's: +1 초록, +2 초록·파랑,
	// +3 파랑, +4 파랑·보라, +5 보라, +6 보라·빨강, +7 빨강, +8 빨강·주황, +9 주황, +10 빛나는 노랑 (11-27; was 하양·검정 in V3_10's look) - drafts of those
	// names), put on per AuraColourSplit: 0 = the overlay's own two colours (Color 1 -> Color 2 along the weapon), 1 =
	// the overlay tinted colour 1 and its noise layer colour 2, -1 = the pack's own colours. AuraLookFrom[i] = another
	// system whose overlay materials and tints are worn instead (none now: +10 was V3_10's until the user made it yellow).
	FString AuraSystem[10] = { TEXT(""), TEXT("/Game/MeleeWeaponAura_VFX/VFX/V1/NS_StylizedWeapon_V1_01.NS_StylizedWeapon_V1_01"),
		TEXT(""), TEXT("/Game/MeleeWeaponAura_VFX/VFX/V2/NS_StylizedWeapon_V2_01.NS_StylizedWeapon_V2_01"),
		TEXT(""), TEXT("/Game/MeleeWeaponAura_VFX/VFX/V3/NS_StylizedWeapon_V3_01.NS_StylizedWeapon_V3_01"),
		TEXT(""), TEXT("/Game/MeleeWeaponAura_VFX/VFX/V4/NS_StylizedWeapon_V4_01.NS_StylizedWeapon_V4_01"),
		TEXT(""), TEXT("/Game/MeleeWeaponAura_VFX/VFX/V5/NS_StylizedWeapon_V5_01.NS_StylizedWeapon_V5_01") };
	FLinearColor AuraColour1[10] = { AuraGreen(), AuraGreen(), AuraBlue(), AuraBlue(), AuraPurple(), AuraPurple(), AuraRed(), AuraRed(), AuraOrange(), AuraYellow() };
	FLinearColor AuraColour2[10] = { AuraGreen(), AuraBlue(), AuraBlue(), AuraPurple(), AuraPurple(), AuraRed(), AuraRed(), AuraOrange(), AuraOrange(), AuraYellow() };
	FString AuraLookFrom[10] = { TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT("") };
	int32 AuraColourSplit = 0; // (the user is shown A and B; 0 until they pick)
	// The odd levels (no AuraSystem): colour only, no sparks, trail or smoke (the user, 2026-11-26), in AuraColour1, by
	// AuraTintWay: 0 = the next level's overlay material (a dynamic copy in the colour) as the weapon's own overlay
	// material - no Niagara; 1 = the next level's system with only its weapon and overlay emitters on. (Both shown to
	// the user, Saved/AuraTint/Sheet.png; they picked a = 0, 2026-11-26.)
	int32 AuraTintWay = 0;
	// The kick's 강화 look (the user, 2026-11-27: the aura only; the leg particles before it went out): a faint tint
	// over the whole body and a band of light round its outline, in the level's colours.
	// M_EFP_BodyGlow (Tools/Env/make_body_glow.py): the body's outline blurred outward AuraGlowRadius cm (AuraGlowUp
	// times as far above it), at AuraGlowIntensity, over a tint of AuraGlowFill on the body itself; a level's two colours
	// AuraGlowSplit 0: the first close to the body, the second further out - the user's pick (11-27, the second of the two
	// sheets, Saved/BodyGlow/Levels5_inout); 1: the first at the feet, the second at the head, turning over the middle
	// AuraGlowSplitBlend of the body's height. The user, 2026-11-27
	// (later): an anime aura rising a little and wavering - not just the outline moving: a band AuraGlowRadius cm wide
	// whose bright and dark grain flows up at AuraGlowRiseSpeed and whose edge wavers and breaks into tongues.
	FString AuraGlowMaterial = TEXT("/Game/EFP/Materials/M_EFP_BodyGlow.M_EFP_BodyGlow");
	// By 강화 level +1..+10 (the user, 2026-11-27: "1~10단계까지 굵기 조절… 더 화려하게… 일렁거림을 5단계부터"): the band's
	// width (cm), how much further it reaches above the body, brightness, waver 0..1 (0 = a calm still band; the grain's
	// flow, the edge's wobble and its breaking into tongues all scale with it) and the flow's speed. The numbers are
	// the planning session's first draft (the old single look near +7), spread wider where neighbouring levels looked
	// alike on the sheet (Saved/BodyGlow/Levels3/Sheet_levels.png) - not the user's numbers; to be tuned on sight.
	float AuraGlowRadiusAt[10] = { 3.f, 6.f, 9.f, 12.f, 15.f, 18.f, 21.f, 25.f, 30.f, 36.f };
	float AuraGlowUpAt[10] = { 1.f, 1.05f, 1.15f, 1.3f, 1.45f, 1.6f, 1.8f, 2.f, 2.3f, 2.6f };
	float AuraGlowIntensityAt[10] = { 0.4f, 0.58f, 0.75f, 0.9f, 1.05f, 1.2f, 1.4f, 1.6f, 1.85f, 2.1f };
	float AuraGlowWaverAt[10] = { 0.f, 0.f, 0.f, 0.f, 0.3f, 0.5f, 0.65f, 0.8f, 0.9f, 1.f };
	float AuraGlowRiseSpeedAt[10] = { 0.f, 0.f, 0.f, 0.f, 0.8f, 0.9f, 1.f, 1.1f, 1.2f, 1.3f };
	// ...each times these (1 = the table as it is; for -EFPTune nudges across all levels)
	float AuraGlowRadius = 1.f;
	float AuraGlowUp = 1.f;
	float AuraGlowIntensity = 1.f;
	float AuraGlowWaver = 1.f;
	float AuraGlowRiseSpeed = 1.f;
	float AuraGlowFill = 0.25f;
	float AuraGlowSplit = 0.f;
	// In flight (the burst, the glide, the attack - the user, 11-27: "활공에서 게임할 때 보이지 않는다 ... 번지는 효과"):
	// the band AuraGlowFlightWidth as wide, AuraGlowFlightBright as bright, the body's tint AuraGlowFlightFill as strong,
	// and what is under it tinted less (AuraGlowFlightTint; 0.7 standing), easing over AuraGlowFlightEase s - the aim, the
	// targets and the character stay clear. Standing (the select and upgrade screens) it is as the user okayed it.
	float AuraGlowFlightWidth = 0.35f;
	// ...but never thinner on screen than AuraGlowFlightMinScreen + AuraGlowFlightMinPerLevel x level (screen heights:
	// 720p +1 ~10 px, +10 ~17 px of reach - the colour itself about half that) - the glide camera rides far enough back that the cm widths went under a pixel and the
	// aura vanished in flight (the user, 11-27: "달려서 나가면 안 보이게 되네"); at full brightness, with a thin dark rim
	// outside it (AuraGlowFlightEdge) so it reads over sand, sea and sky alike, and wavering AuraGlowFlightWaver as much.
	float AuraGlowFlightMinScreen = 0.012f;
	float AuraGlowFlightMinPerLevel = 0.0012f;
	float AuraGlowFlightEdge = 0.45f; // (0.55 drew black fuzz round +10's wavering band in the kick)
	float AuraGlowFlightWaver = 0.5f;
	// Where in the band an even level's first colour gives way to the second (0..1 of the band, 0.45 standing): lower
	// in flight, so the thin band is mostly the first and the second a thin outer line (+2's blue sank into the sea).
	float AuraGlowSplitAt = 0.45f;
	float AuraGlowFlightSplitAt = 0.2f;
	float AuraGlowFlightBright = 1.f; // (0.5 on 11-27 left it lost on the sand)
	float AuraGlowFlightFill = 0.6f; // (0.3 left +2's colour hard to find in the kick)
	float AuraGlowFlightTint = 0.6f; // (0 left the thin band a washed-out white over the sea; 0.35 turned +2's green cyan there)
	float AuraGlowTint = 0.7f;
	float AuraGlowFlightEase = 0.25f;
	float AuraGlowSplitBlend = 0.16f;
	// The katana stood up (the pack draws along its weapon's Z), fed to the system turned AuraKatanaPitch on the sword.
	FString AuraKatanaUpMesh = TEXT("/Game/EFP/Weapons/Katana/SM_Katana_Up.SM_Katana_Up");
	float AuraKatanaPitch = -90.f;
	static FLinearColor AuraGreen() { return FLinearColor(0.05f, 1.f, 0.12f); }
	static FLinearColor AuraBlue() { return FLinearColor(0.05f, 0.3f, 1.f); }
	static FLinearColor AuraPurple() { return FLinearColor(0.55f, 0.05f, 1.f); }
	static FLinearColor AuraRed() { return FLinearColor(1.f, 0.03f, 0.03f); }
	static FLinearColor AuraOrange() { return FLinearColor(1.f, 0.35f, 0.02f); }
	// (+10: 빛나는 노랑 - bright, clear of +9's orange; G 0.86 went lime in the katana pack's glow, Saved/AuraColours/Ten)
	static FLinearColor AuraYellow() { return FLinearColor(1.f, 0.75f, 0.05f); }
	// The boss's pick: sorties a stage for the rest of the run (출격 횟수 +1).
	int32 BossBonusAttempts = 1;
	// The upgrade scene on the launch deck (AEFPForge, rail frame: X toward the island from the rail start, Y right,
	// m; the 2026-11-26 shot after the user's reference): the anvil, the NPC ForgeNpcBehind m behind it (+Y) facing the
	// camera, the camera on the -Y side looking down ForgeCamPitch deg at the anvil's top (+ ForgeLook*), ForgeCamDist m
	// off - ForgeCamPushPerLevel nearer per level of the weapon on it - tilted ForgeCamRoll deg. They pop in
	// (ForgePopTime s, ForgePopOvershoot past full size on the way).
	float ForgeAnvilX = 2.2f;
	float ForgeAnvilY = 0.3f;
	float ForgeAnvilScale = 1.f;
	// The anvil raised ForgeAnvilLift cm off the deck on a stand (the user, 2026-11-26, in EFP_ForgeCam: +76 cm), the stand
	// an asset scaled to that height (ForgeStandMesh, its footprint ForgeStandWidth times its own).
	float ForgeAnvilLift = 76.f;
	FString ForgeStandMesh = TEXT("/Game/Cabin_Lake/Meshes/Barrel/SM_Barrel_01.SM_Barrel_01");
	float ForgeStandWidth = 1.f;
	float ForgeNpcBehind = 0.55f;
	float ForgeNpcBehindX = 0.f;
	float ForgeNpcYaw = 0.f;
	float ForgePopTime = 0.35f;
	float ForgePopOvershoot = 0.15f;
	float ForgeNpcDelay = 0.15f;
	float ForgeCamDist = 1.396f; // (the user placed the camera in EFP_ForgeCam, 2026-11-26)
	float ForgeCamPitch = 25.f;
	float ForgeCamYaw = 0.f;
	float ForgeCamRoll = 0.f;
	float ForgeCamPushPerLevel = 0.03f;
	float ForgeLookX = 0.01f;
	float ForgeLookY = 0.f;
	float ForgeLookUp = 0.2095f; // (over the raised anvil: the camera where the user put it)
	float ForgeFov = 50.f;
	float ForgeBlend = 0.8f;
	// What lies on the anvil: the katana (its grip ForgeKatanaX m toward +X of the anvil's middle, the blade along -X),
	// and for the kick the foot (ForgeFoot*), the character standing ForgeKickerX m off the anvil's middle.
	float ForgeKatanaX = 0.35f;
	float ForgeKatanaY = 0.f;
	float ForgeKatanaUp = 3.f; // cm
	float ForgeKatanaPitch = 0.f;
	float ForgeKatanaYaw = 0.f;
	float ForgeKatanaRoll = 90.f;
	float ForgeFootX = 0.1f;
	float ForgeFootY = 0.f;
	float ForgeFootUp = 4.f; // cm
	float ForgeKickerX = 0.95f;
	float ForgeKickerY = 0.f;
	float ForgeKickerYaw = 0.f;
	// ...or, as the user placed her in EFP_ForgeCam (2026-11-26), her body exactly there: ForgeKickerPlaced, its feet
	// ForgeKickerAt cm off the anvil's spot (rail frame) and turned ForgeKickerRot (pitch, yaw, roll; the mesh's own).
	bool bForgeKickerPlaced = true;
	FVector ForgeKickerAt = FVector(6.04, 11.58, 22.5);
	FRotator ForgeKickerRot = FRotator(0.0, 90.0, -50.0);
	FString ForgeKickPose = TEXT("AS_Trooper_KickHold");
	float ForgeKickPoseTime = 0.f;
	// The hammer (the pack's demo maul, ForgeHammerLength cm long, gripped ForgeHammerGrip of the way up its handle) in
	// the NPC's ForgeHammerArm hand; a 강화 is two strikes (UEFPForgeNpcAnimInstance, FEFPForgeStrikeTimes): cocked over
	// ForgeStrikeRaise s, the head brought down onto the anvil over ForgeStrikeFall (the clank), bounced off it over
	// ForgeStrikeBounce, cocked again over ForgeStrikeAgain, the second blow, back to the idle over ForgeStrikeBack.
	// (the new Melee Weapon Aura pack's demo maul, the user's word 2026-11-26 - as the old pack's was)
	FString ForgeHammerMesh = TEXT("/Game/MeleeWeaponAura_VFX/Demo/Meshes/MeleeWeapons/SM_Weapons_metal_maul.SM_Weapons_metal_maul");
	float ForgeHammerLength = 45.f;
	float ForgeHammerGrip = 0.15f;
	float ForgeHammerPitch = 0.f;
	float ForgeHammerYaw = 0.f;
	float ForgeHammerRoll = 90.f;
	float ForgeHammerOffX = 0.f;
	float ForgeHammerOffY = 0.f;
	float ForgeHammerOffZ = 0.f;
	FString ForgeHammerArm = TEXT("l"); // (the arm on the screen's right as she faces the camera)
	// her fingers round the handle: each finger joint / the thumb's last two turned this far about its bending axis (deg)
	float ForgeGripCurl = -60.f;
	float ForgeGripThumb = -30.f;
	// (2026-12-01, the user: the hammering natural - the whole upper body by IK; before: the straight arm turned at
	// the shoulder, Raise 0.22 / Fall 0.08 / Back 0.2)
	float ForgeStrikeRaise = 0.3f;
	float ForgeStrikeFall = 0.12f;
	float ForgeStrikeBounce = 0.09f;
	float ForgeStrikeAgain = 0.24f;
	float ForgeStrikeBack = 0.35f;
	float ForgeStrikeHeadUp = 5.f;  // cm over the anvil's top the head's middle comes to (its face on what lies there)
	float ForgeStrikeAtX = 0.f;     // where on the anvil's top, from its middle (rail frame, cm)
	float ForgeStrikeAtY = 0.f;
	// cocked: the fist from the shoulder (out to her side / forward / up, cm), the hammer tilted this far back per unit up
	// (and leaning this far out to her side)
	float ForgeStrikeCockOut = 14.f;
	float ForgeStrikeCockFwd = 2.f;
	float ForgeStrikeCockUp = 22.f;
	float ForgeStrikeCockTilt = 0.5f;
	float ForgeStrikeCockLean = 0.3f;
	// the blow: the fist a hammer's length from the head toward this spot from the shoulder (out / forward / down, cm)
	float ForgeStrikeHandOut = 20.f;
	float ForgeStrikeHandFwd = 22.f;
	float ForgeStrikeHandDown = 12.f;
	float ForgeStrikeBounceTurn = 0.18f; // the bounce: the head back up this share of the way to cocked, the hand up cm
	float ForgeStrikeBounceUp = 3.f;
	// the elbow's line from the shoulder (out to her side / forward / down, cm)
	float ForgeStrikeElbowOut = 40.f;
	float ForgeStrikeElbowFwd = 5.f;
	float ForgeStrikeElbowDown = 25.f;
	// the spine (deg over spine_01..03): back and turned away cocked, forward and into it on the blow
	float ForgeStrikeLeanBack = 5.f;
	float ForgeStrikeLean = 12.f;
	float ForgeStrikeTwist = 8.f;
	// The clank (the user, 2026-12-01: "철과 철끼리 부딪히는 묵직한 소리"), three sounds at once (an empty one: left out),
	// chosen by measuring the pack's WAVs (Tools/Audio/export_clank_candidates.py + measure_wavs.py):
	//  - the body: Shield_Metal_Impact - metal with a low end (54 % of it under 300 Hz, partials 136 / 247 / 346 Hz,
	//    160 ms to fall 20 dB), a little lower still;
	//  - the ring: the old clank, Blacksmithing - by itself a thin "tink" (65 % over 3 kHz, 0.2 % under 300 Hz, gone
	//    in 50 ms: what the user heard as light), now quieter and pitched down over the body;
	//  - the weight: Hit_Generic_5 - a thump (82 % under 300 Hz).
	// The second blow a little higher than the first.
	// 2026-12-03 the user: "강화할 때 기존의 까랑까랑한 소리로 변경" - back to the bright ring alone, Blacksmithing at its
	// own pitch and the volume it had before 12-01; the body and thud layers are emptied (paths above if wanted again).
	FString ForgeStrikeSound = TEXT("/Game/Free_Sounds_Pack/cue/Blacksmithing_1-1_Cue.Blacksmithing_1-1_Cue");
	float ForgeStrikeVolume = 0.8f;
	float ForgeStrikePitch = 1.f;
	FString ForgeStrikeLowSound;
	float ForgeStrikeLowVolume = 1.f;
	float ForgeStrikeLowPitch = 0.85f;
	FString ForgeStrikeThudSound;
	float ForgeStrikeThudVolume = 0.5f;
	float ForgeStrikeThudPitch = 1.f;
	float ForgeStrikeSecondPitch = 1.06f;
	// A ring off the blow, flat on the anvil (the user, 2026-12-01: "vfx 이용해서"; empty: none).
	FString ForgeHitSystem = TEXT("/Game/Vefects/Easy_Shockwaves_VFX/VFX/Shockwaves/Particles/VFX_Shockwave_01_White_Small_1s.VFX_Shockwave_01_White_Small_1s");
	float ForgeHitScale = 0.25f;
	// The sparks of each clank (the user, 2026-11-27: the RPG Environment VFX pack's forge sparks), where the hammer's
	// head meets the anvil, ForgeSparksUp cm over its top; told to stop ForgeSparksStop s later (the pack's system may
	// loop: one burst per clank, the sparks already out live on).
	FString ForgeSparksSystem = TEXT("/Game/RPGEnvironmentVFX/VFX/Niagara/NS_ForgeSparks.NS_ForgeSparks");
	float ForgeSparksScale = 1.4f; // (1 before 2026-12-01: more of them with the heavier blow)
	float ForgeSparksUp = 2.f;
	float ForgeSparksStop = 0.15f;
	// The NPC's body: Fab's Mechanic Girl (IdaFaber, added by the user 2026-11-26) in its pack's idle (empty: only the spot).
	// How the anime look treats the NPC (2026-11-26: as scenery it flattened her skin to a bluish white): 0 as scenery,
	// 1 as a character (the villains' treatment: EFP::CharacterStencil), 2 left out like the playable characters
	// (EFP::PlayerStencil, and their own lights) - the user's pick, 2026-11-26.
	float ForgeNpcLook = 2.f;
	FString ForgeNpcMesh = TEXT("/Game/IdaFaber/Meshes/Girl/SK_MechanicGirl_01.SK_MechanicGirl_01");
	FString ForgeNpcIdle = TEXT("/Game/IdaFaber/Demo/Animations/Girl/AS_UE5_MF_Idle.AS_UE5_MF_Idle");
	FString ForgeAnvilMesh = TEXT("/Game/EFP/Forge/SM_Anvil.SM_Anvil");
	float ObserveDuration = 2.f;
	float ObserveCloseupDuration = 1.f;
	float SortieFullDuration = 3.5f;
	float SortieWideShare = 0.45f;
	float SortieShortDuration = 0.8f;
	float ObserveSkipAfter = 0.2f;  // any key turns the deck in the observe shot after this
	float DeckTurnTime = 1.6f;      // s: the deck turning from along the train to the island (the user, 11-25)
	float DeckTurnHold = 0.4f;      // s: then held in the observe shot before scouting
	// Its sound (2026-12-03, the user: "점프대가 회전할 때 중장비가 회전하는 소리"; AEFPLaunchRail::SetTurnMotor): the
	// motor loop's volume, its level when barely moving (x DeckTurnVolume), pitch slow..fast, fade at the end; the
	// knocks of setting off and locking in place.
	float DeckTurnVolume = 0.9f;
	float DeckTurnIdleLevel = 0.55f;
	float DeckTurnPitch[2] = { 0.8f, 1.1f };
	float DeckTurnFadeOut = 0.25f;
	float DeckTurnStartVolume = 0.8f;
	float DeckTurnStopVolume = 1.f;
	float SortieSkipAfter = 0.15f;  // and the sortie cut after this
	float SortieRailBlend = 0.6f;   // wide train shot -> rail shot
	// Scouting on the train (2026-11-19 readability report): the observe and the weapon select folded into the wait for
	// Space; the Space that skipped the look must not sortie too. Between attempts a top-down summary of what is left.
	float ScoutConfirmAfter = 0.2f;
	float SummaryDuration = 1.5f;   // (unused since 2026-11-25: the summary waits for Space)
	float SummarySkipAfter = 0.2f;
	// The summary's A / D swing the hovering train round the island this fast (deg/s; it goes round at about 4.3 by
	// itself), so the next bearing is picked in a second or two (2026-11-25, the user).
	float SummaryTurnRate = 120.f;
	float WeaponPopTime = 0.12f;    // the picked chip swells 1 -> 1.15 -> 1 in this
	// A boss that faces the sortie (1-5, v2) turns towards the train while scouting at most this fast (deg/s; the
	// train goes round at about 5.5), and holds still from the sortie on.
	float BossTurnRate = 20.f;
	// A target counts as seen from a bearing when a line to its body or head from either of these points on that side
	// (m off it horizontally, m above it) is clear: a glide's dive line and a low run-in.
	float ExposureProbeFar = 45.f;
	float ExposureProbeFarUp = 22.f;
	float ExposureProbeNear = 28.f;
	float ExposureProbeNearUp = 8.f;

	// --- Feedback ---
	float HitstopDuration = 0.08f;
	float HitstopTimeScale = 0.05f;
	int32 MaxHitstopsPerKick = 2;
	float ShakeAmplitude = 0.6f;
	float ShakeDuration = 0.3f;
	// The kick's hit by the gauge's grade, [Normal, Good, Perfect] (2026-11-25, docs/타격감보고서.md 1순위: the hit felt
	// the same at every grade). Good keeps the spec's 0.08 s and shake ×1. Hitstop in real s (the world pause, so no
	// gameplay change), shake a share of ShakeAmplitude, the crack (KickHit) and boom (KickBoom) volume and pitch, and
	// under them on Perfect only a low layer (KickSub: the large explosion pitched down, a sub drop with a long tail).
	float KickHitstop[3] = { 0.045f, 0.08f, 0.135f };
	// (2026-11-26, after youtube.com/shorts/IzV4CWA9qr0 and its comments - by far the most agreed with: the shake is too
	// much, keep it for the hits that matter, scale it by the hit and let it be turned off. The view's shake was
	// 0.7 / 1 / 1.3: about 1.4° / 2.9° / 5° of turn at the peak. Now Normal barely nudges (0.5°), Good 1.9°, and the
	// full 5° is Perfect's alone. The pad keeps the old strengths (KickRumble): a rumble makes no one seasick.)
	float KickShake[3] = { 0.4f, 0.8f, 1.3f };
	float KickRumble[3] = { 0.7f, 1.f, 1.3f };
	// What the kick stops in without breaking it (a stone wall, armour) shakes in place through that hitstop, along the
	// kick: ±KickJolt cm by the grade, dying away (UEFPTimeSubsystem::Jolt; the look only, the body is not moved). The
	// struck side's own answer to the hit - until now such a stop had the camera's shake and nothing on the thing hit.
	float KickJolt[3] = { 2.5f, 4.f, 6.f };
	// (2026-12-03, playtest "타격 사운드 약함: 맞을 때 더 묵직한 소리": all pitched down - the crack had no pitch of its own,
	// the boom was 1.1 / 1 / 0.9 - Normal's boom 0.5 loud, and the low layer, 0.9 on Perfect alone at 0.6, now under
	// every grade, lower.)
	float KickHitVolume[3] = { 0.9f, 1.f, 1.f };
	float KickHitPitch[3] = { 0.85f, 0.8f, 0.72f };
	float KickBoomVolume[3] = { 0.8f, 1.f, 1.f };
	float KickBoomPitch[3] = { 0.9f, 0.8f, 0.7f };
	float KickSubVolume[3] = { 0.6f, 0.8f, 1.f };
	float KickSubPitch = 0.5f;
	// Shake as trauma (2026-11-25, 타격감보고서 3순위; Core/EFPTrauma.h). A shake of strength s (s × ShakeAmplitude, as
	// asked for: the kick's KickShake, the katana's ReleaseShake, the burst's) adds TraumaPerShake × s, which drains
	// TraumaDecay per real s; the camera turns up to ShakeMaxTurn (pitch, yaw) / ShakeMaxRoll deg and moves up to
	// ShakeMaxOffset m, times trauma², along a Perlin noise at ShakeFrequency Hz. (Before: a random position jitter of
	// s × 0.6 m fading over 0.3 s - about 11° of jitter 3 m behind the trooper, read as the screen trembling.)
	float TraumaPerShake = 0.7f;
	float TraumaDecay = 1.f;
	float ShakeMaxTurn = 6.f;
	float ShakeMaxRoll = 4.f;
	float ShakeMaxOffset = 0.1f;
	float ShakeFrequency = 15.f;
	// Pad rumble with every shake (3순위): intensity RumblePerShake × s², RumbleBase + RumbleExtra × s² real s, all
	// motors, played through a hitstop (the world pause) - a Perfect kick (s 1.3) 1.0 × 0.3 s, Good 0.6 × 0.2 s, Normal
	// 0.3 × 0.12 s. A pad only: nothing happens with keyboard and mouse.
	float RumblePerShake = 0.6f;
	float RumbleBase = 0.05f;
	float RumbleExtra = 0.15f;
	// The sound of things breaking (2026-11-25, 타격감보고서 2순위: the collapse was silent). Every block breaking plays
	// its material's break (glass, wood, stone; at most BreakVoices at once, the oldest cut), every villain dying a kill
	// thump, every drum going off a blast; and when CollapseBreaks blocks break within CollapseWindow real s, a low
	// rumble of debris (pitched CollapsePitch) at most every CollapseEvery s.
	float BreakVolume[3] = { 0.55f, 0.6f, 0.7f }; // glass, wood, stone
	float BreakPitch[3] = { 1.5f, 1.f, 0.9f };
	int32 BreakVoices = 6;
	float KillVolume = 0.9f;
	// Under every kill a low body thud (KillThud: the punch at KillThudPitch; 2026-12-03, playtest: hits not heavy enough).
	float KillThudVolume = 0.8f;
	float KillThudPitch = 0.55f;
	float BlastVolume = 1.f;
	int32 CollapseBreaks = 2;
	float CollapseWindow = 0.6f;
	float CollapseEvery = 2.5f;
	float CollapseVolume = 0.9f;
	float CollapsePitch = 0.65f;
	// A kill as a beat of its own (2026-11-26, the same clip: the enemy's reaction, a UI on it, and its comments: "how
	// well the enemy's reaction shows matters most", "the hitstop, the struck one's feedback"). Each villain going down:
	//  - holds the world KillHitstop real s (at most one every KillHitstopEvery, so a row dying together is one beat and
	//    not a stutter; not inside a slow motion); the last one of the stage LastKillHitstop, before its slow motion.
	//    Only with the player's camera on (AEFPPlayer::bDriveCamera), like the katana's slow motion: tests and replays
	//    run as before. A pause changes no physics either way.
	//  - sounds its thump KillChainPitch higher for every kill within KillChainWindow real s of the one before (up to
	//    KillChainMax steps): a chain climbs.
	//  - shows its points over where it stood for KillPopLife real s (HUD: "+750" in gold, KillPopSize px at 1080p,
	//    rising KillPopRise px; 0 life = none).
	float KillHitstop = 0.04f;
	float KillHitstopEvery = 0.2f;
	float LastKillHitstop = 0.12f;
	float KillChainWindow = 3.f;
	float KillChainPitch = 0.06f;
	int32 KillChainMax = 8;
	float KillPopLife = 0.9f;
	float KillPopSize = 34.f;
	float KillPopRise = 44.f;
	float FinishSlowmoDuration = 1.5f;
	float FinishSlowmoTimeScale = 0.3f;
	float BaseFixedTimestep = 0.02f;

	// --- Camera ---
	// The attack shot's height over the trooper along the view's up (m; 3 m behind, FOV 95). 0.5 (world up) until
	// 2026-11-25: the trooper covered the reticle mid-screen; at 1.1 the body sits below it.
	float AttackCamUp = 1.1f;
	float MouseSensitivity = 0.12f;
	float GlidePitchMin = -60.f;
	float GlidePitchMax = 30.f;
	float GlideDefaultPitch = -15.f;
	float ObserveCameraHeight = 14.f;
	// Blends into each shot (s, real time: slow motion does not slow them). 0 = cut.
	float BlendObserve = 0.5f;
	float BlendRun = 0.3f;
	float BlendGlide = 0.3f;
	float BlendAttack = 0.15f;
	float BlendWatch = 0.5f;
	float BlendLastKill = 0.5f;
	float BlendScout = 0.6f;
	// Scout shot: a long lens from behind the trooper at the structure (kept in the middle; the train going round turns
	// it), the trooper standing in the lower left. Right mouse held narrows it to ScoutZoomFov.
	// The trooper stands out past the flatcar's outer edge (the deck is centred on the car), so the line to the
	// structure must pass over the car: the structure sits in the upper half and the trooper low on the left, far
	// enough apart that it does (2026-11-19). Zooming in brings the structure to the middle.
	// (Fov in the engine's terms like every shot: about 31° across the 16:9 screen, 10° zoomed; see ScreenTangents.)
	// The character select before the game (2026-11-24; inside the train's last car since 2026-11-29, AEFPCharacterSelect):
	// the selectable characters on the presidential coach's lounge chairs (FEFPCoachLounge), their hips SelectSeatIn cm
	// from the chair's middle. The wide shot looks square at the row from SelectWideOffWall m inside the far wall,
	// SelectWideUp m over the floor, at SelectWideLookUp m up the seat back (the user's subway photo). A picked one gets
	// the close shot: SelectCloseBack m in front of her, SelectCloseSide m toward the bench's end (her outer side),
	// SelectCloseCamDrop m under her head, looking at SelectCloseLookDrop m under it; the camera eases between shots over about SelectCamEase s. The lounge's four
	// ceiling lamps: SelectLampCandela each.
	float SelectSeatIn = -2.f;
	float SelectWideOffWall = 0.06f;
	float SelectWideUp = 1.2f;
	float SelectWideLookUp = 1.05f;
	float SelectWideFov = 78.f;
	float SelectCloseBack = 1.85f;
	float SelectCloseSide = 0.45f;
	float SelectCloseCamDrop = 0.06f;
	float SelectCloseLookDrop = 0.22f;
	float SelectCloseFov = 44.f;
	float SelectCamEase = 0.22f;
	float SelectLampCandela = 6.f;
	// Lina's crossfade between her two sittings (right leg crossed / left, 2026-12-03): s, slow enough that the legs swap over
	float SelectLegSwapBlend = 0.7f;
	// Grandma on the select (2026-12-03): the smug smile while she sits tall (Mouth_Smile_L, a little less on the right)
	// and the wince when picked (her pretend bad back), morph weights 0..1.
	float SelectGrandmaSmile = 0.35f;
	float SelectGrandmaWince = 1.f;
	// The playable characters' own lights (AEFPCharacterLights, 2026-11-24): lux (the sun is 8) and where each comes
	// from round the camera - degrees toward its right from straight behind it (the rim: from behind the subject), and up.
	float CharKeyLux = 5.f;
	float CharKeySide = 30.f;
	float CharKeyUp = 35.f;
	float CharFillLux = 2.f;
	float CharFillSide = -50.f;
	float CharFillUp = 5.f;
	float CharRimLux = 6.f;
	float CharRimSide = 25.f;
	float CharRimUp = 25.f;
	// The title screen's film (2026-11-25, AEFPTitleScene): the train flies aerobatics, its three cars each following the
	// engine along the path. Speeds (m/s): it comes on at TitleStartSpeed and is yanked up to TitleTrainSpeed, reaches
	// TitleDiveSpeed down the dive, brakes to TitlePullSpeed pulling out, TitleLoopSpeed in the loop. The S-turns turn up to
	// TitleSlalomTurn deg/s, the dive goes TitleDiveAngle deg down, the skim out of it TitleSkimHeight m over the sea; the
	// path starts TitleStartBack m before the island and TitleStartSide m off it. The couplers: a TitleCouplerHz spring
	// (damping ratio TitleCouplerDamping), TitleCouplerGain cm of slack per cm/s² the engine pulls with, stretching up to
	// TitleCouplerStretch cm and closing up to TitleCouplerClose cm (there it knocks back). Cameras: the approach
	// TitleApproachSide m off its right, TitleApproachUp m up, where it is TitleApproachPassAt s in; the drone
	// TitleDroneBack m behind the last car and TitleDroneUp m up; the dive's TitleDiveCamSide m off the pull-out,
	// TitleDiveCamUp m over the sea; the loop's TitleLoopCamSide m off its side; the flyby TitleFlybyUnder m under it.
	float TitleStartSpeed = 22.f;
	float TitleTrainSpeed = 36.f;
	float TitleDiveSpeed = 47.f;
	float TitlePullSpeed = 33.f;
	float TitleLoopSpeed = 44.f;
	float TitleSlalomTurn = 40.f;
	float TitleDiveAngle = 38.f;
	float TitleSkimHeight = 8.f;
	float TitleStartBack = 320.f;
	float TitleStartSide = 170.f;
	float TitleCouplerHz = 1.3f;
	float TitleCouplerDamping = 0.2f;
	float TitleCouplerGain = 2.5f;
	float TitleCouplerStretch = 80.f;
	float TitleCouplerClose = 35.f;
	float TitleApproachPassAt = 2.2f;
	float TitleApproachSide = 30.f;
	float TitleApproachUp = -4.f;
	float TitleDroneBack = 30.f;
	float TitleDroneUp = 10.f;
	float TitleDiveCamSide = 45.f;
	float TitleDiveCamUp = 3.f;
	float TitleLoopCamSide = 80.f;
	float TitleFlybyUnder = 6.f;
	float TitleRunningVolume = 0.9f;
	float TitleHandheld = 1.6f; // deg: the hand-held shake on RyuPerf's shot
	// Grandma's tumbling pass: the wide shot from TitleTumbleCamSide m off the deck's left side travels with her and settles
	// at TitleTumbleStopX m down the deck (her leap off its back end in the open); she leaps TitleLeapLift m/s up off it.
	float TitleTumbleStopX = 1.4f;
	float TitleLeapLift = 2.5f;
	float TitleTumbleCamSide = 9.f;
	float TitleConfirmAfter = 0.3f;
	float SelectConfirmAfter = 0.3f; // a Space left over from the last screen doesn't pick at once
	float BlinkHold = 0.f; // dev (-EFPTune=BlinkHold=1): the characters' lids held this far shut (FEFPBlink)
	float ScoutCameraDistance = 22.f; // m from the trooper's chest
	float ScoutFov = 24.f;
	float ScoutZoomFov = 7.5f;
	float ScoutZoomTime = 0.25f;
	FVector2D ScoutTrooperScreen = FVector2D(-0.55f, -0.5f); // where the chest sits on screen (-1..1, + right / up)
	FVector2D ScoutStructureScreen = FVector2D(0.f, 0.5f);   // where the structure (its anchor + 2.5 m) sits
	// The briefing look and the scouting screen lay everything outside the work zone a little darker (spec 지역 배경,
	// 2026-11-21; M_EFP_ZoneDim, Tools/Env/make_zone_dim_material.py): by ZoneDimAmount, its edge fading over
	// ZoneDimSoftEdge m, faded in and out over ZoneDimFadeTime s (real time). Stages without a zone (the bosses) stay.
	float ZoneDimAmount = 0.35f;
	// (1.5 m left a band of undimmed sand round the darker zone pad that read as a white glow on screen, 2026-11-22:
	// the fade is short now, right at the yellow line)
	float ZoneDimSoftEdge = 0.2f;
	float ZoneDimFadeTime = 0.4f;
	// The work zone's border shines (2026-11-26, the user: the yellow square should glow so it reads from far away;
	// M_EFP_ZoneGlow, Tools/Env/make_zone_glow.py; AEFPStage::PaintZone): a curtain of light ZoneGlowHeight m up from
	// each painted line, ZoneGlowIntensity at the paint, and a flat glow over the paint itself (ZoneGlowFlat) with a
	// fainter halo ZoneGlowHalo m either side, for the view from above. 0 intensity: none of it.
	float ZoneGlowIntensity = 3.f;
	float ZoneGlowHeight = 2.2f;
	float ZoneGlowFlat = 2.f;
	float ZoneGlowHalo = 0.45f;
	float PopupLife = 1.2f;         // HUD popup: shown this long
	float PopupShrink = 0.15f;      // from 1.6× to 1× in this
	float ScoreBumpTime = 0.25f;
	float AimFallbackDistance = 180.f;
	float AimRayLength = 500.f;

	// --- Debris ---
	int32 DebrisPerBlockMin = 6;
	int32 DebrisPerBlockMax = 8;
	float DebrisLifetime = 3.f;
	int32 DebrisMax = 200;

	float LaunchSpeed(EGaugeGrade G) const { return LaunchSpeeds[(int32)G]; }
	float PowerMultiplier(EGaugeGrade G) const { return PowerMultipliers[(int32)G]; }
	float KickPower(EGaugeGrade G) const { return KickBasePower * PowerMultipliers[(int32)G]; }
	int32 KatanaBudget(EGaugeGrade G) const { return KatanaCutBudget[(int32)G]; }
	float AltitudeMultiplier(float Altitude) const;
	EGaugeGrade GradeFor(float GaugeValue) const;

	/** The shared instance every system reads. */
	static const FEFPTuning& Get();
};
