// The trooper (spec: 조작, 출격 연출·게이지·팡 출발·도약, 활공). Ready at the rail start, set the gauge, burst
// ("팡!") along the rail, leave the lip at 20°, glide, kick. Moved by code every frame (one fixed 0.02 s step at
// 50 fps); contact comes from sphere sweeps, never physics callbacks.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Core/EFPTypes.h"
#include "Player/EFPRampPath.h"
#include "Player/EFPDashSteer.h"
#include "Core/EFPWeaponStats.h"
#include "Core/EFPBlink.h"
#include "EFPPlayer.generated.h"

class UCameraComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UAnimSequence;
class UEFPKickComponent;
class UEFPKatanaComponent;
class UEFPTrooperAnimInstance;
class UNiagaraComponent;

UENUM(BlueprintType)
enum class EEFPPlayerState : uint8
{
	Idle,
	Ready,
	Burst,
	Gliding,
	Kicking,
	Done,
	Charging, // katana: dashing down the aim until close to something
	Slashing, // katana: the cut and the short lunge after it
};

/** Who flies this attempt: the kicker (power budget, straight line) or the swordsman (diagonal cut). */
UENUM(BlueprintType)
enum class EEFPWeapon : uint8
{
	Kick,
	Katana,
};

UENUM(BlueprintType)
enum class EEFPAttemptEnd : uint8
{
	KickFinished,
	Collided,
	OutOfBounds,
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPGauge, EGaugeGrade);
DECLARE_MULTICAST_DELEGATE(FOnEFPPlayerEvent);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPAttemptEnded, EEFPAttemptEnd);

UCLASS()
class FAPROJECT_API AEFPPlayer : public APawn
{
	GENERATED_BODY()

public:
	AEFPPlayer();

	/**
	 * The ride line and the structure anchor (for the out-of-bounds radius). With a Frame (the rail riding on the
	 * flying train), the line is held in the frame's space and moves with it: the trooper stands, crouches and runs on
	 * the moving rail, and leaves it along the rail's direction at that moment (the train's speed is not added).
	 */
	void SetCourse(const FEFPRampPath& Path, const FVector& StructureAnchor, USceneComponent* Frame = nullptr);
	/** Back to the rail start, idle. */
	void ResetToStart();
	/** Crouch at the start; after the lead-in the gauge fills once. */
	void BeginReady();

	// --- Input (from the player controller) ---
	void PressGauge();
	void PressAttack();
	/** X: A/D turn (-1..1). Y: W dives (+1), S flares (-1). In a dash (kick or charge) A/D/W steer it a little. */
	void SetSteer(const FVector2D& Steer) { SteerInput = Steer; }
	/** Mouse delta (pixels), glide only. */
	void AddLook(float DX, float DY);

	// --- State ---
	EEFPPlayerState GetState() const { return State; }
	EGaugeGrade GetGrade() const { return Grade; }
	bool IsGaugeJudged() const { return bGaugeJudged; }
	/** Whether the aim disc shows, and where (tests). */
	bool IsAimMarkerShown() const;
	FVector GetAimMarkerLocation() const;
	/** Crouched on the rail gathering power, the gauge swinging (between the first Space and the second). */
	bool IsGaugeActive() const { return bGaugeActive; }
	double GetGaugeStartTime() const { return GaugeStart; }
	float GetGaugeValue() const { return GaugeValue; }
	float GetRideSpeedMS() const { return RideSpeed; }
	/** World time of the "팡!" burst (speed lines, camera lag). */
	double GetBurstStartTime() const { return BurstStartTime; }
	float GetForwardSpeedMS() const { return ForwardSpeed; }
	float GetVerticalSpeedMS() const { return VerticalSpeed; }
	FVector GetHeading() const { return Heading; }
	FVector GetFeet() const { return Feet; }
	FVector GetBodyCenter() const;
	/** After the attempt: down on something below (the fall after a kick or a crash is over). */
	bool HasLanded() const { return bLanded; }
	/** A glide that ran into something without attacking (2026-12-03, the user): the body goes limp, a ragdoll on its
	 *  physics asset, until the next attempt. */
	bool IsRagdoll() const { return bRagdoll; }
	/** Footsteps heard so far (each foot coming down in the run). */
	int32 GetStepsTaken() const { return StepsTaken; }
	/** The flight wind's loudness, 0..1 (rises with the speed in the air). */
	float GetWindLevel() const { return WindLevel; }
	/** The gauge tone's level (0 silent .. 1 while the gauge swings). */
	float GetGaugeHumLevel() const { return GaugeHumLevel; }
	/** Height of the body centre above the ground or sea straight below (m); y + 2 if nothing is under it. */
	float GetAltitudeM() const;
	float GetAltitudeMultiplier() const;
	/** Kick power from the gauge alone. */
	float GetKickPower() const;
	float GetLastKickPower() const { return LastKickPower; }
	float GetLastKickAltitudeMultiplier() const { return LastKickAltitudeMultiplier; }
	FVector GetAimDirection() const;
	/** Where the kick would go now: body centre -> the first thing under the screen centre (or 180 m ahead). */
	FVector GetKickDirection() const;
	const FEFPRampPath& GetRamp() const { return Ramp; }
	UEFPKickComponent* GetKick() const { return Kick; }
	UEFPKatanaComponent* GetKatana() const { return Katana; }
	void SetWeapon(EEFPWeapon InWeapon);
	/** Puts on a playable character's body and clips (EFPAssets::Character; the character select). Between attempts. */
	void SetCharacter(int32 Index);
	int32 GetCharacter() const { return CharacterIndex; }
	/** Shows or hides the body and the sword (hidden behind the character select's row). */
	void SetBodyShown(bool bShown);
	EEFPWeapon GetWeapon() const { return Weapon; }
	/** The weapons as the run has made them (강화 levels, RyuPerf's growth; AEFPGameMode sets them). The sword is drawn
	 *  KatanaSize times as big. */
	void SetWeaponStats(const FEFPWeaponStats& InStats);
	const FEFPWeaponStats& GetWeaponStats() const { return WeaponStats; }
	/** The 강화 aura's levels (UEFPWeaponAura: each level's pack system on the weapon). */
	void SetAuraLevels(int32 KickLevel, int32 KatanaLevel);
	class UEFPWeaponAura* GetAura() const { return Aura; }
	/** An attack effect's point colour (Base, its own) in the weapon in hand's 강화 colour - Slot 0 the level's first,
	 *  1 its second, -1 the one-colour pick (AttackColourSingle) - at Base's brightness; Base itself at +0. */
	FLinearColor AttackColour(const FLinearColor& Base, int32 Slot) const;
	static FLinearColor AttackColourAt(const FLinearColor& Base, int32 Level, int32 Slot);
	/** A HUD weapon colour (Base) for weapon W: its 강화 colour when HudLevelColours reaches Need (1 aim marks, 2 the chip). */
	FLinearColor HudColour(EEFPWeapon W, const FLinearColor& Base, int32 Need) const;
	/** How big a weapon's attack effects are drawn apart from their reach (EFPGrowth::FxScale: as tuned at +8, the
	 *  user 11-27); what shows a reach (the aim mark, the cut line's length) follows the reach itself. */
	float KickFxScale() const;
	float KatanaFxScale() const;
	float AttackFxScale() const { return Weapon == EEFPWeapon::Katana ? KatanaFxScale() : KickFxScale(); }
	UStaticMeshComponent* GetBlade() const { return Blade; }
	/** The upgrade scene (AEFPForge): held still in Clip at Time, standing at Where (its feet, facing its +X), moved so the
	 *  right foot is on FootAt when given (the kick on the anvil); a null Clip lets go. */
	void SetStaged(UAnimSequence* Clip, float Time, const FTransform& Where, const FVector* FootAt = nullptr, bool bWhereIsBody = false);
	bool IsStaged() const { return StagedClip != nullptr; }
	/** The sword laid down at At (world; the sword's own frame) instead of held (the katana on the anvil); null: back in the hand. */
	void LayBlade(const FTransform* At);
	/** Gliding with the katana: the charge along the aim would cut something (the aim dot turns sky blue). */
	bool IsKatanaInReach() const { return bKatanaInReach; }
	/** What the aim (the kick's disc, or what the katana's charge would reach) lies on now, if anything; it is told so
	 *  each frame (AEFPDamageableBody::MarkAimed: a banded support's hazard band pulses). */
	AActor* GetAimedActor() const { return AimedActor.Get(); }
	EEFPAttemptEnd GetLastEnd() const { return LastEnd; }
	/** The direction of the attack under way (kick or katana). */
	FVector GetAttackDirection() const;
	UCameraComponent* GetCamera() const { return Camera; }
	USkeletalMeshComponent* GetModel() const { return Model; }
	UEFPTrooperAnimInstance* GetTrooperAnim() const;
	/** The body's turn while kicking: the kick pose's straight leg along Direction, its back to the sky. */
	/** The spin into an attack: one full turn (rad) about the attack line over SpinTime s, fast at first, easing out. */
	static float AttackSpin(float Since, float SpinTime);
	float GetAttackSpin() const;
	/** The attack's start burst went off this attempt (any grade: a puff of wind, or at Perfect the sonic-boom ring;
	 *  tests: the spawned systems can't be seen headless). */
	bool HasSonicBoomed() const { return bSonicBoomed; }
	/** Momentum (spec 킥 연출): sonic-boom rings this attempt (Perfect: at the burst and the attack's start), and Good's
	 *  shock ring at the burst. */
	int32 GetSonicBoomRings() const { return SonicBoomRings; }
	int32 GetShockRings() const { return ShockRings; }
	/** Speed shockwaves this attempt (UpdateSpeedShock): the ring where the body first got past SpeedShockSpeed, and the
	 *  ones left behind while it stays that fast. */
	int32 GetSpeedShockRings() const { return SpeedShockRings; }
	bool IsOverShockSpeed() const { return bOverShockSpeed; }
	/** Flight vapour (Vapor* tuning), at speed - the burst, the glide, the attack: vapour wisps off the hands at
	 *  Good, off the hands and feet at Perfect, nothing at Normal; at Perfect also a mist behind the body and more
	 *  motion blur when it is fast. (The two wind lines that ran here before are gone: the user, 2026-11-27.) */
	static bool WantsFlightVapor(EEFPPlayerState InState, EGaugeGrade InGrade);
	/** How many streaks a grade has: 0, 2 (the hands), 4 (the hands and the feet). */
	static int32 VaporLineCount(EGaugeGrade InGrade);
	int32 GetVaporLinesRunning() const { return VaporLinesRunning; }
	/** How much of the mist and the blur a speed (m/s) brings: 0 below VaporSpeedMin, 1 from VaporSpeedFull. */
	static float VaporLevelFor(float Speed);
	float GetVaporLevel() const { return VaporLevel; }
	/** Where limb i's wisps start this frame (hand_l, hand_r, foot_l, foot_r). */
	FVector GetVaporLineAt(int32 i) const { return i >= 0 && i < 4 ? WispFrom[i] : FVector::ZeroVector; }
	int32 GetLiveWisps() const;
	bool AreVaporLinesOn() const { return bVaporLinesOn; }
	int32 GetLiveMistPuffs() const;
	/** The dash's steering so far (spec 돌진 중 미세 조향). */
	const FEFPDashSteer& GetDashSteer() const { return DashSteer; }
	static FQuat KickFacing(const FVector& Direction, const FVector& Heading);
	/**
	 * The katana's staged cut (FEFPTuning KatanaHold*, AEFPCameraManager): the real time the last staged cut was made
	 * (-1: none this attempt), when its hold let go (-1: still holding), and where it was (the cut line's middle and
	 * the way the blade went).
	 */
	double GetCutTime() const { return CutTime; }
	double GetCutReleaseTime() const { return CutReleaseTime; }
	FVector GetCutCentre() const { return CutCentre; }
	FVector GetCutDirection() const { return CutDir; }
	/** Real time of the last slash made (a cut, or -EFPSlashTest's), and how many so far (dev shots). */
	double GetSlashStamp() const { return SlashStamp; }
	int32 GetSlashCount() const { return SlashCount; }
	/** The slash trails drawn along the cut line (tests). */
	const TArray<TObjectPtr<UNiagaraComponent>>& GetSlashTrails() const { return SlashTrails; }

	FOnEFPGauge OnGaugeResolved;
	FOnEFPPlayerEvent OnBurst;
	/** The first Space on the rail: down into the crouch, gathering power. */
	FOnEFPPlayerEvent OnGaugeStarted;
	FOnEFPPlayerEvent OnLaunched;
	FOnEFPPlayerEvent OnKickStarted;
	FOnEFPAttemptEnded OnAttemptEnded;

	/** The camera follows the trooper itself (until the stage camera director is ported). */
	UPROPERTY(EditAnywhere, Category = "EFP")
	bool bDriveCamera = true;

	/** Dev: ticking this in the details panel during PIE presses Space once (it clears itself). */
	UPROPERTY(EditAnywhere, Transient, Category = "EFP|Debug")
	bool bDebugPressSpace = false;

	// --- Test hooks ---
	/**
	 * Puts the trooper in the air and kicks at once, skipping rail and glide. AltitudeMultiplier < 0 measures
	 * the height as in play; 1 checks a solution as if kicked from the neutral 40 m.
	 */
	void DebugKickFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade, float AltitudeMultiplier = -1.f);
	/** Locks the gauge at a value as if Space was pressed. */
	void DebugPressGauge(float Value);
	/** Katana tests: in the air at Center and charging (or cutting at once) along Direction. */
	void DebugChargeFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade);
	void DebugSlashFrom(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade);
	/** The second click during a charge. */
	void DebugCutNow() { if (State == EEFPPlayerState::Charging) bSlashRequested = true; }

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Judge(float Value);
	void StartBurst();
	void RideStep(float Dt);
	void Launch();
	void GlideStep(float Dt);
	void Contact(UPrimitiveComponent* Comp, const FVector& Dir);
	void StartRagdoll(const FVector& Dir, float SpeedMS);
	void StopRagdoll();
	void RagdollStep(float Dt);
	bool bRagdoll = false;
	float RagdollStill = 0.f;
	void StartKick();
	void KickStep(float Dt);
	void StartCharge();
	void ChargeStep(float Dt);
	void StartSlash(const FVector& Direction);
	/** The swing let go: its sound, shake and look (at once, or after the staged hold). */
	void ReleaseCut();
	void SlashStep(float Dt);
	/** The cut's look: the slash trails along the cut line across Centre, and (bHit) the hit burst there. */
	void PlaySlashFx(const FVector& Centre, const FVector& Direction, bool bHit);
	/** The old look, off by default (FEFPTuning::bKatanaCrescent): the crescent laid on the cut line. */
	void PlaySlashCrescent(const FVector& Centre, const FVector& Sweep, const FVector& Normal);
	/** The crescent drawing on and fading (real time). */
	void UpdateSlashArc();
	/** The trails carried along the cut line (real time): laid at its start (unlit), lit, carried along. */
	void PlaceSlashTrails(const FVector& Centre, const FVector& Direction);
	void LightSlashTrails();
	void UpdateSlashTrails();
	/** Each trail's spawn-rate parameter and its own rate (held at 0 until lit; None: the system has neither name). */
	TArray<TPair<FName, float>> TrailRates;
	int32 TrailsPlacedFor = -1;
	uint64 TrailsPlacedFrame = 0;
	int32 TrailsCount = 0;
	bool bTrailsArmed = false;
	double CutTime = -1.0;
	double CutReleaseTime = -1.0;
	bool bCutPending = false;
	bool bCutHit = false;
	FVector CutCentre = FVector::ZeroVector;
	FVector CutDir = FVector::ForwardVector;
	double SlashStamp = -1.0;
	int32 SlashCount = 0;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> SlashTrails;
	/** The line the trails run along (each its own, shortened and set off across it), when they set off (real). */
	TArray<FVector> TrailFrom;
	TArray<FVector> TrailTo;
	FVector TrailBow = FVector::ZeroVector;
	double TrailStart = -1.0;
	/** Dev: -EFPSlashTest plays the slash every 1.6 s half a blade ahead while standing on the rail. */
	void SlashTestTick();
	double NextSlashTest = 0.0;
	double SlashArcStart = -1.0;
	void DebugAirborne(const FVector& CenterUE, const FVector& Direction, EGaugeGrade InGrade);
	void UpdateKatanaProp();
	void EndAttempt(EEFPAttemptEnd Reason);
	void Teleport(const FVector& NewFeet);
	void UpdateModel(float Dt);
	void UpdateCamera(float Dt);

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> Root;
	/** The trooper's body (Tester mesh), turned and placed by code each frame; see UpdateModel. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USkeletalMeshComponent> Model;
	/** The face blinks (2026-11-29). */
	FEFPBlink Blink;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UEFPKickComponent> Kick;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UEFPKatanaComponent> Katana;
	/** The sword (SM_Katana), placed in the right fist each frame (shown with the katana). */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Blade;
	/** The 강화 aura (the weapons' look by level). */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UEFPWeaponAura> Aura;
	/**
	 * The blade's swing (the user, 2026-11-24: its trail only while the blade swings): the strip the blade sweeps, kept
	 * in the body's own space so the lunge doesn't drag it out down the line the camera rides (UpdateSwingTrail).
	 */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UProceduralMeshComponent> SwingTrail;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SwingTrailMat;
	struct FSwingSample
	{
		FVector Base = FVector::ZeroVector; // the blade's inner end and tip, in the body mesh's space
		FVector Tip = FVector::ZeroVector;
		double Time = 0.0;
	};
	TArray<FSwingSample> SwingSamples;
	void UpdateSwingTrail();
	/** The cut's crescent, laid on the cut line (PlaySlashFx), with M_KatanaSlash. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UProceduralMeshComponent> SlashArc;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SlashArcMat;
	// (The sky-blue cut line laid where a charge would cut is gone, 2026-11-21: it was a stopgap; the aim dot still
	// turns sky blue when the charge would reach something.)
	TWeakObjectPtr<AActor> AimedActor;
	FEFPDashSteer DashSteer;
	int32 SonicBoomRings = 0;
	int32 ShockRings = 0;
	/** Gathering power: the pack's basic aura round the crouched trooper. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UNiagaraComponent> ChargeAura;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UAudioComponent> FlightWind;
	float WindLevel = 0.f;
	bool bWasDiving = false;
	void UpdateFlightWind(float Dt);
	/** The timing gauge swinging (2026-12-03, the user): a charged tone whose pitch rides the gauge up and down. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<class UAudioComponent> GaugeHum;
	float GaugeHumLevel = 0.f;
	void UpdateGaugeHum(float Dt);
	double LastDustPuff = -1.0;
	bool bAuraOn = false;

	EEFPPlayerState State = EEFPPlayerState::Idle;
	EGaugeGrade Grade = EGaugeGrade::Normal;
	bool bGaugeJudged = false;
	bool bGaugeActive = false;
	float GaugeValue = 0.f;
	double ReadyStart = 0.0;
	double GaugeStart = 0.0;
	bool bBurstRequested = false;
	bool bAttackRequested = false;
	bool bSlashRequested = false;
	bool bKatanaInReach = false;
	EEFPWeapon Weapon = EEFPWeapon::Kick;
	FEFPWeaponStats WeaponStats;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> StagedClip;
	float StagedTime = 0.f;
	FTransform StagedWhere = FTransform::Identity;
	bool bStagedFoot = false;
	bool bStagedBody = false;
	FVector StagedFoot = FVector::ZeroVector;
	bool bBladeLaid = false;
	double BurstStartTime = 0.0;
	double LaunchTime = 0.0;
	/** When the kick or the katana's charge began (the spin into it, the sonic boom). */
	double AttackStartTime = -100.0;
	bool bSonicBoomed = false;
	bool bLanded = false;
	bool bFootDown[2] = { true, true };
	int32 StepsTaken = 0;
	float AfterFallSpeed = 0.f; // m/s, down
	void AfterFallStep(float Dt);
	/** The air breaking at the attack's start: at Perfect the sonic-boom ring and haze, else a puff of wind. */
	void SonicBoom(const FVector& At, const FVector& Direction);
	/** The ring(s) at the burst: Good one shock ring, Perfect the sonic boom. */
	void BurstRing(const FVector& At, const FVector& Direction);
	void SpawnRing(const FVector& At, const FVector& Direction, float Scale, bool bHaze);

	/** Point and tangent on the ride line now (in the moving frame, if any). */
	FVector CoursePoint(double Distance, FVector& OutTangent) const;
	/** Flat unit direction of the ride line now (toward the island). */
	FVector CourseForward() const;
	/** On the moving rail but not running yet: carried along with it. */
	void RideAlong();

	FEFPRampPath Ramp;
	/** Ramp in CourseFrame's space (same distances), when the course moves. */
	FEFPRampPath RampLocal;
	TWeakObjectPtr<USceneComponent> CourseFrame;
	FVector RampForward = FVector::ForwardVector;
	FVector BoundsCenter = FVector::ZeroVector;
	double RideDistance = 0.0;

	/** Feet position (Unreal cm). */
	FVector Feet = FVector::ZeroVector;
	FVector Heading = FVector::ForwardVector;
	FVector RideDirection = FVector::ForwardVector;
	float RideSpeed = 0.f;     // m/s
	float ForwardSpeed = 0.f;  // m/s
	float VerticalSpeed = 0.f; // m/s
	FVector2D SteerInput = FVector2D::ZeroVector;
	float Tilt = 0.f;
	float DiveCam = 0.f;       // 0..1: how far the glide camera has gone into its dive framing (FEFPTuning::DiveCam*)
	float AimYaw = 0.f;
	float AimPitch = 0.f;
	float LastKickPower = 0.f;
	float LastKickAltitudeMultiplier = 1.f;
	float DebugAltitudeMultiplier = -1.f;
	bool bDebugDirection = false;
	FVector DebugDirection = FVector::ForwardVector;
	FVector CameraFollow = FVector::ZeroVector;

	// --- Presentation: the clips per state (3D Platformer bundle on the Tester + the kick, Tools/Anim) ---
	struct FClips
	{
		UAnimSequence* Idle = nullptr;
		UAnimSequence* IdleKick = nullptr;   // waiting on the train with the kick: loosening the legs, bouncing
		UAnimSequence* IdleKatana = nullptr; // ... with the katana: the sword resting on the right shoulder
		UAnimSequence* Ready = nullptr;
		UAnimSequence* Sprint = nullptr;
		UAnimSequence* Flip = nullptr;
		UAnimSequence* Glide = nullptr;
		UAnimSequence* Dive = nullptr;
		UAnimSequence* Flare = nullptr;
		UAnimSequence* KickStart = nullptr;
		UAnimSequence* KickHold = nullptr;
		UAnimSequence* Fall = nullptr;
		UAnimSequence* Hit = nullptr;
		UAnimSequence* Land = nullptr;
		UAnimSequence* Charge = nullptr; // crouched deep, gathering power (between the two Spaces)
		UAnimSequence* Run = nullptr;    // the sprint with the arms flung back
		UAnimSequence* Dash = nullptr;  // katana charge: flat out, sword back (before the Sword_Animations clips); now its flight
		UAnimSequence* DashStart = nullptr; // the dash's start: the katana's takeoff and again every few seconds of flight
		UAnimSequence* Slash = nullptr; // katana cut: the diagonal swing (before the Sword_Animations clips)
		// The katana in the air (the user, 2026-11-24: Sword_Animations, Tools/Anim/retarget_sword_air_to_tester.py)
		UAnimSequence* AirDodge = nullptr;        // flight: the forward combat air dodge, looped
		UAnimSequence* AirStrikeStart = nullptr;  // the charge: Air_To_Floor_01's start, then its loop
		UAnimSequence* AirStrikeLoop = nullptr;
		UAnimSequence* AirStrikeEnd = nullptr;    // the charge ran into something (cut or not): its end
		UAnimSequence* AirCombo = nullptr;        // a cut made in the air (the second click): Air combo 06's last swing
		// ... and on the train (the user, 2026-11-24): the combat idle, the power attack's charge (start, then its
		// loop) while the gauge swings, the fast run with the sword along the rail.
		UAnimSequence* SwordIdle = nullptr;
		UAnimSequence* SwordChargeStart = nullptr;
		UAnimSequence* SwordChargeLoop = nullptr;
		UAnimSequence* SwordRun = nullptr;
	};
	void LoadClips();
	FClips Clips;
	/** Kept alive for the clips above (held by raw pointer for brevity). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> ClipRefs;
	EEFPPlayerState ShownState = EEFPPlayerState::Idle;
	bool bShownOnce = false;
	/** Which KatanaFlightDashEvery beat of the flight the dash's start last played on (-1: none yet). */
	int32 FlightDashBeat = -1;
	/** The sword is fixed to the hand bone (UpdateKatanaProp, once). */
	bool bBladeInHand = false;
	/** Which playable character this is (EFPAssets::Character). */
	int32 CharacterIndex = 0;
	/** The katana's last swing (AirStrikeEnd / AirCombo), played out before the fall takes over. */
	UAnimSequence* Finisher = nullptr;
	/** This attempt's charge ran into something (the cut, if any, was made on contact, not in the air). */
	bool bChargeContact = false;
	EEFPAttemptEnd LastEnd = EEFPAttemptEnd::KickFinished;

	/** Gliding: the red disc where a kick now would land (the kick sphere's sweep, spec: HUD 예상 타격 지점). */
	void UpdateAimMarker();
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> AimMarker;
	/** Speed you can see: shockwave rings once the glide or the attack is fast enough (SpeedShock* tuning). */
	void UpdateSpeedShock(float Dt);
	FVector SpeedShockLast = FVector::ZeroVector;
	bool bSpeedShockArmed = false; // SpeedShockLast is last frame's body centre in flight
	bool bOverShockSpeed = false;
	double SpeedShockTravel = 0.0; // cm since the last ring
	int32 SpeedShockRings = 0;
	double LastRingTime = -100.0;  // (any ring: the attack's own boom stands for the break when it just went off)
	double LastBoomSoundTime = -100.0; // the attack's sonic boom sound (the break makes none right on top of it)
	/** Flight vapour (WantsFlightVapor): the wisps off the hands and feet, the mist puffs behind the legs, the level the
	 *  blur reads. */
	void UpdateFlightVapor(float Dt);
	/** A camera-facing M_EFP_Vapor puff (the wisps' and the mist's), hidden until placed; false if the assets are missing. */
	bool MakeVaporPuff(UStaticMeshComponent*& OutC, UMaterialInstanceDynamic*& OutM);
	bool bVaporLinesOn = false;
	int32 VaporLinesRunning = 0;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WispPuffs;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> WispMats;
	struct FWisp { float Age = -1.f; float Life = 0.14f; FVector At = FVector::ZeroVector; float Turn = 0.f; };
	TArray<FWisp> WispState; // (Age < 0: free)
	FVector WispFrom[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	float WispCarry[4] = { 0.f, 0.f, 0.f, 0.f };
	bool bWispArmed = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> MistPuffs;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MistMats;
	struct FMistPuff { float Age = -1.f; FVector2D Off = FVector2D::ZeroVector; float Turn = 0.f; };
	TArray<FMistPuff> MistState; // (Age < 0: free)
	float MistDebt = 0.f;
	float VaporLevel = 0.f;
	FVector VaporLast = FVector::ZeroVector;
	FVector VaporDirection = FVector::ForwardVector;
	bool bVaporArmed = false;
};
