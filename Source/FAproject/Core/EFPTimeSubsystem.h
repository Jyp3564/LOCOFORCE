// The only writer of the world's time: hitstop (a short world pause) and the last-target slow motion (dilation), both
// timed in real time. With the fixed 50 fps frame each frame is one physics step, so dilation also shrinks the step
// the way Unity shrank fixedDeltaTime. Also relays camera shake requests to whoever draws the camera.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EFPTimeSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEFPShake, float /*Amplitude m*/, float /*Duration s*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnEFPSnap, FVector2D /*ScreenDir*/, float /*Degrees*/, float /*Duration s*/);

UCLASS()
class FAPROJECT_API UEFPTimeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UEFPTimeSubsystem* Get(const UObject* WorldContext);

	void Hitstop(float Duration, float Scale);
	/** Default kick hitstop (0.08 s at ×0.05). */
	void Hitstop();
	void Slowmo(float Duration, float Scale);
	/** Grandma's ability (2026-11-26): everything at Scale for Duration real s, on its own - the katana's and the last
	 *  kill's slow motion run beside it, the slower of them wins. */
	void AbilitySlow(float Duration, float Scale);
	bool IsAbilitySlowActive() const;
	/** Real s left of it (0: none). */
	float AbilitySlowLeft() const;
	/** Lifts a hitstop now (the katana's cut goes into slow motion instead). */
	void ClearHitstop();
	void ResetAll();
	/** Strength 1 = the spec's kick shake. Adds camera trauma (AEFPCameraManager) and rumbles the pad with it - as hard
	 *  as RumbleStrength says when given (the kick's lower grades shake the view less than they rumble). */
	void Shake(float Strength = 1.f, float RumbleStrength = -1.f);
	/** The player's screen-shake setting (H: 1, 0.5 or 0; 2026-11-26): the camera's share of every shake and snap times
	 *  this. The pad's rumble, the hitstop and the sounds are not touched by it. */
	float ViewShakeScale = 1.f;
	/**
	 * The struck body's own share of a hit (2026-11-26): Body's look - its mesh parts that neither collide nor simulate,
	 * never the physics body - shakes along Axis, ±AmplitudeCm fading to nothing over Duration real s. It runs through
	 * the hitstop's pause (that is when it shows) and the parts are back where they were when it ends.
	 */
	void Jolt(AActor* Body, const FVector& Axis, float AmplitudeCm, float Duration);
	bool IsJolting() const { return Jolts.Num() > 0; }
	int32 JoltCount = 0; // tests
	/** One push of the view: the picture moves ScreenDir (x right, y down; unit) up to Degrees and back, half a sine
	 *  over Duration real s (the katana's stroke). */
	void Snap(const FVector2D& ScreenDir, float Degrees, float Duration);
	FOnEFPSnap OnSnap;
	int32 SnapCount = 0; // tests
	/** Pad rumble: Intensity (0..1) ramping to 0 over Duration real s, played through a hitstop. */
	void Rumble(float Intensity, float Duration);
	/** Tests: the last rumble asked for (headless there is no pad). */
	float LastRumbleIntensity = 0.f;
	float LastRumbleDuration = 0.f;
	float PeakRumbleIntensity = 0.f; // the strongest since a test set it to 0
	int32 RumbleCount = 0;

	bool IsSlowmoActive() const;
	bool IsHitstopActive() const;
	float CurrentScale() const { return AppliedScale; }

	FOnEFPShake OnShake;

	/** Tests: turn hitstop off to compare physics with and without it. */
	bool bHitstopEnabled = true;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UEFPTimeSubsystem, STATGROUP_Tickables); }
	/** Must keep ticking while the hitstop pause holds the world, or it would never lift it. */
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	double Now() const;
	void Apply();

	double HitstopUntil = -1.0;
	float HitstopScale = 1.f;
	double SlowmoUntil = -1.0;
	float SlowmoScale = 1.f;
	double AbilitySlowUntil = -1.0;
	float AbilitySlowScale = 1.f;
	float AppliedScale = 1.f;
	bool bFrozen = false;
	struct FJolt
	{
		TWeakObjectPtr<class USceneComponent> Comp;
		FVector Base = FVector::ZeroVector; // its relative place before the jolt
	};
	TArray<FJolt> Jolts;
	FVector JoltAxis = FVector::ZeroVector;
	float JoltAmplitude = 0.f;
	double JoltStart = 0.0;
	double JoltEnd = 0.0;
	void UpdateJolt();
	void EndJolt();
	UPROPERTY()
	TMap<int32, TObjectPtr<class UForceFeedbackEffect>> RumbleEffects;
};
