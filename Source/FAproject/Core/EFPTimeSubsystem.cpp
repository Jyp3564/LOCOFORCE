#include "Core/EFPTimeSubsystem.h"
#include "Core/EFPTuning.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ForceFeedbackEffect.h"
#include "GameFramework/ForceFeedbackParameters.h"
#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"

UEFPTimeSubsystem* UEFPTimeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UEFPTimeSubsystem>() : nullptr;
}

bool UEFPTimeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

double UEFPTimeSubsystem::Now() const
{
	return GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
}

void UEFPTimeSubsystem::Hitstop(float Duration, float Scale)
{
	if (Duration <= 0.f || !bHitstopEnabled) return;
	HitstopUntil = FMath::Max(HitstopUntil, Now() + Duration);
	HitstopScale = Scale;
	Apply();
}

void UEFPTimeSubsystem::Hitstop()
{
	const FEFPTuning& T = FEFPTuning::Get();
	Hitstop(T.HitstopDuration, T.HitstopTimeScale);
}

void UEFPTimeSubsystem::Slowmo(float Duration, float Scale)
{
	SlowmoUntil = Now() + Duration;
	SlowmoScale = Scale;
	Apply();
}

void UEFPTimeSubsystem::AbilitySlow(float Duration, float Scale)
{
	AbilitySlowUntil = Now() + FMath::Max(0.f, Duration);
	AbilitySlowScale = FMath::Clamp(Scale, 0.01f, 1.f);
	Apply();
}

bool UEFPTimeSubsystem::IsAbilitySlowActive() const
{
	return Now() < AbilitySlowUntil;
}

float UEFPTimeSubsystem::AbilitySlowLeft() const
{
	return (float)FMath::Max(0.0, AbilitySlowUntil - Now());
}

void UEFPTimeSubsystem::ClearHitstop()
{
	HitstopUntil = -1.0;
	Apply();
}

void UEFPTimeSubsystem::ResetAll()
{
	HitstopUntil = SlowmoUntil = AbilitySlowUntil = -1.0;
	EndJolt();
	Apply();
}

void UEFPTimeSubsystem::Shake(float Strength, float RumbleStrength)
{
	const FEFPTuning& T = FEFPTuning::Get();
	// (the camera's share goes by the player's setting; at 0 the shake is still asked for, with nothing in it)
	OnShake.Broadcast(T.ShakeAmplitude * Strength * ViewShakeScale, T.ShakeDuration);
	// The pad rumbles with it (s²: the strong hits stand out).
	const float R = RumbleStrength >= 0.f ? RumbleStrength : Strength;
	const float S2 = R * R;
	Rumble(FMath::Min(1.f, T.RumblePerShake * S2), T.RumbleBase + T.RumbleExtra * S2);
}

void UEFPTimeSubsystem::Snap(const FVector2D& ScreenDir, float Degrees, float Duration)
{
	if (Degrees <= 0.f || Duration <= 0.f) return;
	SnapCount++;
	OnSnap.Broadcast(ScreenDir.GetSafeNormal(), Degrees * ViewShakeScale, Duration);
}

void UEFPTimeSubsystem::Jolt(AActor* Body, const FVector& Axis, float AmplitudeCm, float Duration)
{
	if (!Body || AmplitudeCm <= 0.f || Duration <= 0.f || Axis.IsNearlyZero()) return;
	EndJolt(); // one at a time: the last one's parts go back first
	TInlineComponentArray<UMeshComponent*> Parts(Body);
	for (UMeshComponent* C : Parts)
	{
		// The look only: what collides or simulates is the body the physics (and every replay) goes by.
		if (!C || C == Body->GetRootComponent() || !C->GetAttachParent() || !C->IsVisible()) continue;
		if (C->IsSimulatingPhysics() || C->GetCollisionEnabled() != ECollisionEnabled::NoCollision) continue;
		Jolts.Add({ C, C->GetRelativeLocation() });
	}
	if (Jolts.Num() == 0) return;
	JoltAxis = Axis.GetSafeNormal();
	JoltAmplitude = AmplitudeCm;
	JoltStart = Now();
	JoltEnd = JoltStart + Duration;
	JoltCount++;
	UpdateJolt();
}

void UEFPTimeSubsystem::UpdateJolt()
{
	if (Jolts.Num() == 0) return;
	const double T = Now();
	if (T >= JoltEnd)
	{
		EndJolt();
		return;
	}
	// Driven in along the blow first, then back and forth 25 times a second (every frame at the fixed 50), dying away
	// over the hitstop - Sakurai's rule for the struck side: the shake shrinks, so it never sits out of place.
	const float Fade = 1.f - (float)((T - JoltStart) / (JoltEnd - JoltStart));
	const float Side = FMath::Cos(UE_TWO_PI * 25.f * (float)(T - JoltStart)) >= 0.f ? 1.f : -1.f;
	const FVector Off = JoltAxis * (JoltAmplitude * Fade * Side);
	for (const FJolt& J : Jolts)
		if (USceneComponent* C = J.Comp.Get())
		{
			C->SetRelativeLocation(J.Base);
			C->AddWorldOffset(Off);
		}
}

void UEFPTimeSubsystem::EndJolt()
{
	for (const FJolt& J : Jolts)
		if (USceneComponent* C = J.Comp.Get()) C->SetRelativeLocation(J.Base);
	Jolts.Reset();
}

void UEFPTimeSubsystem::Rumble(float Intensity, float Duration)
{
	if (Intensity <= 0.f || Duration <= 0.f) return;
	LastRumbleIntensity = Intensity;
	LastRumbleDuration = Duration;
	PeakRumbleIntensity = FMath::Max(PeakRumbleIntensity, Intensity);
	RumbleCount++;
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController()) return;
	// One effect per (intensity, duration) to 0.05: a ramp from Intensity down to 0 on every motor. Built at run time
	// so there are no assets to keep in step with the tuning.
	const int32 Key = FMath::RoundToInt(Intensity * 20.f) * 1000 + FMath::RoundToInt(Duration * 20.f);
	TObjectPtr<UForceFeedbackEffect>& Effect = RumbleEffects.FindOrAdd(Key);
	if (!Effect)
	{
		Effect = NewObject<UForceFeedbackEffect>(this);
		FForceFeedbackChannelDetails& C = Effect->ChannelDetails.AddDefaulted_GetRef();
		FRichCurve* Curve = C.Curve.GetRichCurve();
		Curve->AddKey(0.f, Intensity);
		Curve->AddKey(Duration, 0.f);
	}
	FForceFeedbackParameters P;
	P.bIgnoreTimeDilation = true; // the slow motion doesn't stretch it
	P.bPlayWhilePaused = true;    // the hitstop is a pause
	PC->ClientPlayForceFeedback(Effect, P);
}

bool UEFPTimeSubsystem::IsSlowmoActive() const
{
	return Now() < SlowmoUntil;
}

bool UEFPTimeSubsystem::IsHitstopActive() const
{
	return Now() < HitstopUntil;
}

void UEFPTimeSubsystem::Tick(float DeltaTime)
{
	Apply();
	UpdateJolt();
}

void UEFPTimeSubsystem::Apply()
{
	UWorld* W = GetWorld();
	AWorldSettings* WS = W ? W->GetWorldSettings() : nullptr;
	if (!WS) return;
	const double T = Now();

	// Slow motion: dilation. With one step per frame this shrinks the physics step with it, as Unity did
	// (fixedDeltaTime × scale).
	const float Scale = FMath::Min(T < SlowmoUntil ? SlowmoScale : 1.f, T < AbilitySlowUntil ? AbilitySlowScale : 1.f);
	if (Scale != AppliedScale)
	{
		AppliedScale = Scale;
		WS->SetTimeDilation(Scale);
	}

	// Hitstop: Unity ran it at ×0.05 but kept the 0.02 s physics step, so in a 0.08 s hitstop no fixed step (physics,
	// trooper, kick) ran at all. Pause the world for it instead of dilating: a 0.001 s Chaos step reports contact
	// impulses many times too large and breaks things the Unity build doesn't.
	const bool bFreeze = T < HitstopUntil;
	if (bFreeze != bFrozen)
	{
		bFrozen = bFreeze;
		APlayerState* Pauser = nullptr;
		if (bFreeze)
		{
			const APlayerController* PC = W->GetFirstPlayerController();
			Pauser = PC && PC->PlayerState ? PC->PlayerState.Get() : GetMutableDefault<APlayerState>();
		}
		WS->SetPauserPlayerState(Pauser);
	}
}
