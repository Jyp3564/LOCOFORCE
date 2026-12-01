// Shared rules for blocks, targets and explosives: durability, collision damage above a threshold, kick resolution
// and breaking. Breaking is decided here and nowhere else (Chaos fracture is never used to decide it).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/EFPTypes.h"
#include "EFPDamageableBody.generated.h"

class AEFPStage;
class AEFPDamageableBody;
struct FEFPTuning;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPBodyBroken, AEFPDamageableBody*);

UCLASS(Abstract)
class FAPROJECT_API AEFPDamageableBody : public AActor
{
	GENERATED_BODY()

public:
	AEFPDamageableBody();

	/** Stage-wide helpers (debris, effects). Set by the stage right after spawning. */
	void Bind(AEFPStage* InStage) { Stage = InStage; }
	AEFPStage* GetStage() const { return Stage; }

	float GetMaxDurability() const { return MaxDurability; }
	/** How hard the kick finds it: a kick or the kick's shockwave reaching it counts for 1/this of its power (stone:
	 *  KickStoneDurability / its durability) - drums, falls and crushing are as they were. */
	void SetWeaponToughness(float Scale) { WeaponToughness = FMath::Max(0.01f, Scale); }
	float GetWeaponToughness() const { return WeaponToughness; }
	float GetDurability() const { return Durability; }
	bool IsBroken() const { return bBroken; }
	UPrimitiveComponent* GetBody() const { return Body; }
	/** Velocity in m/s (Unity space length; direction in Unreal axes). */
	FVector GetVelocityMS() const;

	FOnEFPBodyBroken OnBroken;

	/** Damage from collisions, shockwaves and explosions. Direction is a unit vector in Unreal axes. */
	virtual void ApplyDamage(float Amount, const FVector& Direction);
	/** Shockwaves (bBlast = false) and explosions (bBlast = true). */
	virtual void ApplyAreaDamage(float Amount, const FVector& Direction, bool bBlast) { ApplyDamage(Amount, Direction); }
	/** Resolves a kick that reaches this body. Returns the power the kick keeps. */
	virtual float ReceiveKick(float Power, const FVector& Direction);
	/** Where the kick reaches it (its centre, world) and the way it goes: called just before ReceiveKick. */
	virtual void NoteKickAt(const FVector& KickCenter, const FVector& Direction) {}

	/** Logs every step's contact impulse (tuning aid). */
	bool bDebugImpacts = false;
	/** (Dev photos, tests) Takes no collision damage for Seconds more (a demo block that should stay whole). */
	void DelayArming(float Seconds);

	/** The player's aim lies on this body this frame (EFPPlayer): its hazard band, if it has one, pulses bright. */
	void MarkAimed();
	bool IsAimed() const;
	/** 0 faint .. 1 aimed at (its band glow, eased). */
	float GetAimGlowLevel() const { return FMath::Max(0.f, AimLevel); }
	bool HasAimGlow() const { return AimGlows.Num() > 0; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual float InitialDurability() const PURE_VIRTUAL(AEFPDamageableBody::InitialDurability, return 1.f;);
	virtual float ImpulseThreshold() const PURE_VIRTUAL(AEFPDamageableBody::ImpulseThreshold, return 1.f;);
	virtual void OnBreak(const FVector& HitDirection) PURE_VIRTUAL(AEFPDamageableBody::OnBreak, );
	/**
	 * Called as an impact event grows. Total is the event's impulse so far (N·s); AlreadyCounted is what earlier
	 * calls in the same event already used.
	 */
	virtual void OnImpact(float Total, float AlreadyCounted);

	/** A hazard band to light up when aimed at: the target glow's additive rim drawn over Comp in Color. */
	void AddAimGlow(class UMeshComponent* Comp, const FLinearColor& Color);
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UMaterialInstanceDynamic>> AimGlows;

	void Break(const FVector& Direction);
	/** Wakes the sleeping bodies touching this one (it is breaking: what rested on it must fall). */
	void WakeNeighbours();
	static constexpr double WakeMarginCm = 15.0;
	bool IsArmed() const;
	const FEFPTuning& Tuning() const;

	/** Every contact the body reports (before it counts toward an impact): who, where, how hard. */
	virtual void NoteContact(UPrimitiveComponent* OtherComp, const FHitResult& Hit, const FVector& NormalImpulse) {}

	UFUNCTION()
	void HandleHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	/** Root physics body, created by the subclass. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UPrimitiveComponent> Body;

	UPROPERTY(Transient)
	TObjectPtr<AEFPStage> Stage;

	float MaxDurability = 1.f;
	float Durability = 1.f;
	float WeaponToughness = 1.f;
	FVector VelocityAtBreak = FVector::ZeroVector;
	bool bBroken = false;

private:
	void ApplyEvent();
	void UpdateAimGlow(float Dt);

	double ArmedAt = 0.0;
	double AimedAt = -100.0;
	float AimLevel = -1.f;

	// One landing reaches us spread over a few physics steps, so a single callback under-reports it. An impact event
	// starts when this step's total contact impulse rises above the steady load and sums the excess over a short
	// window (Unity: 3 steps of 0.02 s; here the same span of game time, so frame rate doesn't change it).
	float StepImpulse = 0.f;
	float StepClosingSpeed = 0.f;
	float Baseline = 0.f;
	bool bInEvent = false;
	double EventEndsAt = 0.0;
	float EventSum = 0.f;
	float EventApplied = 0.f;
	FVector LastVelocity = FVector::ZeroVector;
};
