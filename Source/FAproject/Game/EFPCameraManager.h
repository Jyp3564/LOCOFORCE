// The camera (spec: 카메라): one shot per state, its place worked out afresh every frame, changes only by blending
// (ease in-out, in real time so slow motion does not slow them), and the shake laid on the output alone.
//
// Shots: observe close-up -> observe (behind and above the rail); scout (a long lens from the train at the structure,
// the trooper low left; right mouse zooms); the sortie's wide train shot -> rail shot; run, glide and attack (the
// trooper's own camera, which is also what the aim is taken from; a katana cut that lands is staged over it - a side
// angle in the hold, a whip back on the release); watch (also under the summary); last kill.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/EFPTrauma.h"
#include "EFPCameraManager.generated.h"

class AEFPGameMode;
class AEFPPlayer;

UENUM()
enum class EEFPShot : uint8
{
	None,
	Title,        // the title screen's film (AEFPTitleScene::GetCamera: its own cuts and moves)
	Select,      // the character select: the row on the deck (AEFPCharacterSelect::GetCamera)
	ObserveClose,
	Observe,
	Scout,
	SortieWide,
	SortieRail,
	Run,
	Glide,
	Attack,
	Watch,
	LastKill,
	Forge,        // the upgrade screen: the deck with the anvil and its NPC (AEFPForge::GetCamera)
};

/** A camera place: where, looking where, how wide. */
struct FEFPCameraPov
{
	FVector Location = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	float Fov = 70.f;
};

UCLASS()
class FAPROJECT_API AEFPCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AEFPCameraManager();

	EEFPShot GetShot() const { return Shot; }
	/** Scouting with the right mouse held: 0 the plain long lens .. 1 zoomed in on the structure. */
	float GetScoutZoom() const { return ScoutZoom; }

	/** The shot the game is in now, and its place this frame (also used by tests). */
	static EEFPShot PickShot(const AEFPGameMode& Mode);
	static FEFPCameraPov ShotPov(EEFPShot InShot, const AEFPGameMode& Mode);
	/** Blend time into a shot (0: cut). */
	static float BlendInto(EEFPShot To, EEFPShot From);
	/** Half-width and half-height (tangents) a shot's Fov covers on the 16:9 screen, as the engine draws it. */
	static void ScreenTangents(float Fov, double& OutTanX, double& OutTanY);

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	void OnShake(float Amplitude, float Duration);
	/**
	 * The katana's staged cut (AEFPPlayer::GetCutTime) over the attack shot (InOut), after the user's finisher clip: in
	 * the hold it cuts in to a low angle off the sword arm's side, locked on the stretch between the trooper and the cut
	 * and creeping closer; on the release it whips round to a follow-through angle over his shoulder, off the line he
	 * lunges down, and follows him there. False when no cut is staged.
	 */
	bool StageCut(const AEFPPlayer& P, double Now, FEFPCameraPov& InOut);
	/** The side angle for a new cut, laid out once while the world is frozen (pulled in short of anything solid). */
	void PlanCutAngle(const AEFPPlayer& P);
	/** Dev: -EFPCutShots=0.05,0.2,... screenshots that long (real s) after each slash; -EFPCutShotsQuit=N quits after N. */
	void DevCutShots(const AEFPPlayer* P, double Now);
	/** Dev: -EFPKickFrames=N screenshots N frames from each kick's first contact; -EFPKickShotsQuit=K quits after K. */
	void DevKickShots(const AEFPPlayer* P, double Now);
	int32 KickShotKick = 0;
	int32 KickShotsTaken = 0;
	/** Dev: -EFPShockFrames=N screenshots N frames from each speed shockwave ring (EFPShock_<ring>_<frame>.png). */
	void DevShockShots(const AEFPPlayer* P);
	int32 ShockShotRing = 0;
	int32 ShockShotsTaken = 0;
	/**
	 * Dev: -EFPFilm=<name> films one sortie for a short (the user, 2026-11-27) from angles the game never shows, from
	 * the trooper standing on the rail to gather power until a few seconds after the attack: low in front of her while
	 * she gathers, alongside the run, a camera hung past the lip she leaps over, in front of her and then straight
	 * above her in the glide, on the ground by the structure as she comes in, in profile at the cut, wide for what
	 * falls. Every frame goes to Saved/Film/<name>/f_#####.png (run with -benchmark -fps=60 so a frame is 1/60 s
	 * whatever it takes to draw), the HUD hidden; the run quits when the film is done. False until the film starts.
	 */
	bool FilmPov(const AEFPGameMode& Mode, double Now, FEFPCameraPov& Out);
	void FilmFrame(double Now);
	double FilmStart = -1.0;
	double FilmEnd = -1.0;
	double FilmGlideStart = -1.0;
	double FilmOverAt = -1.0;
	double FilmCutStart = -1.0;
	double FilmDashStart = -1.0;
	double FilmWallStart = 0.0;
	bool bFilmGameNow = false, bFilmWasGame = false;
	int32 FilmFrames = 0;
	uint64 FilmLastFrame = 0;
	bool bFilmLip = false, bFilmDash = false, bFilmCut = false, bFilmWide = false;
	FVector FilmLipAt = FVector::ZeroVector;
	FVector FilmDashAt = FVector::ZeroVector;
	FVector FilmCutAt = FVector::ZeroVector;
	FVector FilmCutLook = FVector::ZeroVector;
	FVector FilmWideAt = FVector::ZeroVector;
	double StagedCut = -1.0;
	FEFPCameraPov CutFrom;
	FEFPCameraPov CutHeldAt;
	FVector CutFocus = FVector::ZeroVector;
	FVector CutCamDir = FVector::ZeroVector;
	double CutCamDist = 0.0;
	double CutFollowFor = -1.0;
	FVector CutFollowAt = FVector::ZeroVector;
	int32 ShotSlash = 0;
	double ShotBase = -1.0;
	int32 NextShot = 0;

	EEFPShot Shot = EEFPShot::None;
	FEFPCameraPov From;
	FEFPCameraPov Last;
	double BlendStart = 0.0;
	float BlendTime = 0.f;
	float ScoutZoom = 0.f;
	double LastUpdate = 0.0;
	bool bShakeBound = false;

	FEFPTrauma Trauma;
	FVector2D SnapDir = FVector2D::ZeroVector;
	float SnapDegrees = 0.f;
	float SnapDuration = 0.f;
	double SnapStart = -1.0;
};
