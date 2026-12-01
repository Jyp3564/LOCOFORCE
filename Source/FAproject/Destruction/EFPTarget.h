// A target: one of the villains, a Sci-Fi Trooper or one of the island's cursed dead standing in a capsule (weak points:
// a glowing orb). How it dies depends on its kind (spec: 목표물, 폭발물, 링아웃); how it goes down on what beat it
// (2026-11-19, the user): it sees a blow coming and tries to shield itself, dies under a crush holding its guard up,
// is thrown back from where a direct blow struck it, slumps from a fall; then it pours away (vertex collapse).

#pragma once

#include "CoreMinimal.h"
#include "Destruction/EFPDamageableBody.h"
#include "Destruction/EFPVillainAnimInstance.h"
#include "EFPTarget.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPhysicsControlComponent;
class AEFPTarget;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPTargetEvent, AEFPTarget*);

/** What beat a villain, for how it goes down. */
UENUM()
enum class EEFPDeath : uint8
{
	Alive,
	/** A fall, or beaten with nothing to fly from: it slumps where it is. */
	Limp,
	/** Something came down on it: it goes down under it, guard up. */
	Crushed,
	/** Struck straight on (the kick, a flying body): the struck part is thrown back first. */
	Struck,
	/** A blast or the kick's shockwave: thrown along it. */
	Blown,
};

UCLASS()
class FAPROJECT_API AEFPTarget : public AEFPDamageableBody
{
	GENERATED_BODY()

public:
	AEFPTarget();

	/**
	 * Call between SpawnActorDeferred and FinishSpawning, after Bind (the stage's region picks the crew: region 1 the
	 * island's cursed dead, else the Sci-Fi Troopers). Radius (m) is for weak points only; Variant picks among a
	 * kind's looks.
	 */
	void Init(ETargetKind InKind, float WeakPointRadiusM = 1.1f, int32 Variant = 0);

	ETargetKind GetKind() const { return Kind; }
	/** Direct hits taken (a big one dies on the second). */
	int32 GetDirectHits() const { return DirectHits; }
	bool HasRungOut() const { return bRangOut; }

	/**
	 * Weak points: the blows it takes before it breaks (1-5's head, 2026-11-25: two). Each blow that would have broken
	 * it counts one - a kick stops on it - and for WeakHitShrugTime after one nothing counts (it reels: a kick's
	 * shockwave or the katana's next cut in the same go is not a second blow). Call before FinishSpawning.
	 */
	void SetHitsToBreak(int32 InHits) { HitsToBreak = FMath::Max(1, InHits); }
	int32 GetHitsToBreak() const { return HitsToBreak; }
	/** Weak points: it takes whole blows only, counted (as one that takes several does), even when one breaks it. */
	void SetCountsBlows(bool bIn) { bCountsBlows = bIn; }
	int32 GetHitsTaken() const { return HitsTaken; }
	int32 GetHitsLeft() const { return FMath::Max(0, HitsToBreak - HitsTaken); }
	static constexpr float WeakHitShrugTime = 1.5f;
	/** A weak point's glowing orb shown or not (off on a boss model's head: the head itself is the weak point). */
	void SetOrbShown(bool bShown);

	/** A blow counted on a weak point that takes more than one, without breaking it (AEFPBoss flinches). */
	FOnEFPTargetEvent OnWeakHit;
	/** A direct kick killed an exposed target. */
	FOnEFPTargetEvent OnBonusKill;
	/** Fell off the island or quay into the sea (and died of it). */
	FOnEFPTargetEvent OnRingOut;

	/** Size multiplier of the capsule: grunt/exposed 1, armoured 1.15, big 1.7. */
	static float SizeMultiplier(ETargetKind Kind);
	/** Capsule centre height above the feet (m): 0.8 × size. */
	static float CenterHeightM(ETargetKind Kind) { return 0.8f * SizeMultiplier(Kind); }
	/** Which trooper plays this kind: grunt Trooper01, armoured Trooper02, exposed Girl01, big Girl02. */
	static int32 VillainIndex(ETargetKind Kind);
	USkeletalMeshComponent* GetVillain() const { return Villain; }
	UEFPVillainAnimInstance* GetVillainAnim() const;
	/** The kind's colour (the hidden silhouette, the map, the edge arrows): grunt cursed green, armoured cold white,
	 *  exposed yellow, big red, weak point orange. */
	static FLinearColor GlowColor(ETargetKind Kind);
	/** Custom-depth stencil per kind (1 grunt, 2 armoured, 3 exposed, 4 big, 5 weak point): the hidden-target
	 *  silhouette's colour (Tools/Env/make_readability_materials.py keeps the same table). */
	static int32 HiddenStencil(ETargetKind Kind);
	/** Standing and drawn into custom depth with its kind's stencil (its silhouette shows through walls). */
	bool ShowsThroughWalls() const;
	/** Beaten and going down as a ragdoll. */
	bool IsRagdoll() const { return bRagdoll; }
	/** What beat it (Alive while it stands). */
	EEFPDeath GetDeath() const { return Death; }
	/** Beaten by a fall (no hit to fly from): it slumped where it was instead of being thrown. */
	bool DiedLimp() const { return Death == EEFPDeath::Limp; }
	/** Struck straight on: where. */
	EEFPStruckPart GetStruckPart() const { return StruckPart; }
	/** The bone of the body part the blow landed on (struck deaths). */
	FName GetStruckBone() const { return StruckBone; }
	/** Its ragdoll time is over and it is pouring away (vertex collapse). */
	bool IsVanishing() const { return bVanishing; }
	/** How far the vanish is (0 .. 1: gone). */
	float GetCollapse() const { return CollapseAmount; }
	/** How far its body is tipped by a stumble now (deg; 0 = standing straight). */
	float GetStaggerDeg() const { return Stagger.Size(); }
	/** Getting back up after it tipped over. */
	bool IsRighting() const { return RightingTime >= 0.f; }
	/** Bracing against something coming at it: how far its guard is up and its head on it (0..1), and whether it is
	 *  something from above (arms over the head) or coming at it (a guard before the face). */
	float GetGuard() const { return Guard; }
	float GetLook() const { return LookW; }
	bool IsGuardOverhead() const { return bGuardOverhead; }
	/** The death "muscles" (Physics Control): how strongly the body still drives itself toward its pose (0 .. 1). */
	float GetMuscle() const { return MuscleLevel; }
	/** Kinematic copies of the blocks round its ragdoll (pushing the body, never pushed). */
	int32 NumCrushers() const { return CrusherBoxes.Num(); }

	/** (Dev photos, tests) Beaten by a direct blow landing at Point (world) going Dir - armour or not. */
	void StrikeAt(const FVector& Point, const FVector& Dir);
	/** (Dev photos, tests) A block (SizeM: Unity x, y up, z) put into the stage at At, moving at VelocityCmS. */
	static class AEFPBlock* LaunchBlock(AEFPStage* InStage, const FVector& At, const FVector& VelocityCmS, const FVector& SizeM,
		EBlockMaterial Material);

	virtual void ApplyDamage(float Amount, const FVector& Direction) override;
	virtual void ApplyAreaDamage(float Amount, const FVector& Direction, bool bBlast) override;
	virtual float ReceiveKick(float Power, const FVector& Direction) override;
	virtual void NoteKickAt(const FVector& KickCenter, const FVector& Direction) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float InitialDurability() const override;
	virtual float ImpulseThreshold() const override;
	virtual void OnImpact(float Total, float AlreadyCounted) override;
	virtual void OnBreak(const FVector& HitDirection) override;
	virtual void NoteContact(UPrimitiveComponent* OtherComp, const FHitResult& Hit, const FVector& NormalImpulse) override;

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UCapsuleComponent> Capsule;
	/** Weak points: the glowing orb. The others: a small badge over the villain's head in its kind's colour. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Visual;
	/** The villain itself (not on weak points), standing in the capsule and falling with it. */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USkeletalMeshComponent> Villain;
	UPROPERTY(Transient)
	TObjectPtr<class UAnimSequence> IdleAnim;
	/** Where the villain mesh faces in its own space (City of Brass +X, the Sci-Fi Troopers +Y). */
	FVector VillainForwardCS = FVector::ForwardVector;
	bool bRagdoll = false;
	EEFPDeath Death = EEFPDeath::Alive;

	// ---- Seeing it coming (EFPTargetReactions.cpp) ----
	struct FThreat
	{
		bool bAny = false;
		FVector At = FVector::ZeroVector; // where it is now (world)
		float TimeToHit = 0.f;
		bool bOverhead = false;
	};
	FThreat FindThreat();
	void UpdateBrace(float Dt);
	TWeakObjectPtr<class AEFPPlayer> Trooper;
	double TrooperLookupAt = -10.0;
	float Guard = 0.f, LookW = 0.f;
	bool bGuardOverhead = true;
	FVector ThreatAt = FVector::ZeroVector;
	double ThreatSeenAt = -1.0;
	double ThreatLastAt = -100.0;
	float ReactionJitter = 0.f;

	// ---- What beat it ----
	struct FContactNote
	{
		TWeakObjectPtr<UPrimitiveComponent> Other;
		FVector Point = FVector::ZeroVector;
		FVector OtherVelocity = FVector::ZeroVector; // cm/s
		FVector MyVelocity = FVector::ZeroVector;    // cm/s
		float Impulse = 0.f;
		/** The closing speed the contact's impulse took out (cm/s): impulse × (1/m + 1/m other). The velocities above
		 *  are read after the solve, when a heavy block that has just hit a light body moves on with it. */
		float ImpactSpeed = 0.f;
		double At = -100.0;
	};
	FContactNote LastContact;
	FVector KickCenter = FVector::ZeroVector, KickDir = FVector::ZeroVector;
	double KickNotedAt = -100.0;
	bool bAreaDamage = false;
	/** What beat it, where the blow landed (world) and the way it went (unit; OutSpeed: how hard, m/s). */
	EEFPDeath ClassifyDeath(const FVector& HitDirection, FVector& OutPoint, FVector& OutDir, float& OutSpeed) const;

	// ---- Going down (EFPTargetReactions.cpp) ----
	void StartRagdoll(EEFPDeath How, const FVector& Was, const FVector& Point, const FVector& Dir, float Speed);
	void StartMuscles(float Strength, FName LooseBone);
	void TickDeath(float Dt);
	UPROPERTY(Transient)
	TObjectPtr<UPhysicsControlComponent> Muscles;
	TArray<FName> MuscleNames;
	double DiedAt = 0.0;
	float MuscleScale = 1.f;
	float MuscleLevel = 0.f;
	EEFPStruckPart StruckPart = EEFPStruckPart::None;
	FName StruckBone;
	// The blocks round it, as kinematic boxes only its ragdoll touches.
	void MakeCrushers();
	void UpdateCrushers(float Dt);
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> CrusherBoxes;
	TArray<TWeakObjectPtr<AEFPDamageableBody>> CrusherSources;
	TArray<FVector> CrusherCentres; // the box's centre in its source's local (unscaled) space

	// ---- The vanish: vertex collapse ----
	double VanishAt = 0.0;
	bool bVanishing = false;
	double VanishedAt = 0.0;
	float CollapseAmount = 0.f;
	FVector CollapseCentre = FVector::ZeroVector;
	float CollapseRadius = 100.f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CollapseMats;
	void UpdateVanish();

	// ---- Alive: stumbles and getting back up ----
	/** A stumble: the body's lean (deg, a horizontal world vector pointing the way it leans) and how fast it changes. */
	FVector2D Stagger = FVector2D::ZeroVector;
	FVector2D StaggerRate = FVector2D::ZeroVector;
	FVector LastVelocityMS = FVector::ZeroVector;
	FQuat VillainBaseRot = FQuat::Identity;
	void UpdateStagger(float Dt);
	/** Getting back up after tipping over: time into it (< 0: not), from/to, and the lower end it rolls up about. */
	float RightingTime = -1.f;
	float TiltedFor = 0.f;
	FQuat RightFrom = FQuat::Identity, RightTo = FQuat::Identity;
	FVector RightPivot = FVector::ZeroVector;
	void UpdateRighting(float Dt);
	float SupportCheckIn = 0.f;
	/** Asleep with nothing under its feet any more (the block it stood on broke): wake it so it falls. */
	void CheckFooting();
	/**
	 * A fall always kills (2026-11-19, the user's 1-2 screenshots: grunts left standing on post tops and on the wreck
	 * after their floor came down): it is beaten (limp) once it is not falling any more and either it is FallDeathDrop
	 * below where it stood, or the floor it stood on has dropped that far, or that floor was broken out from under it.
	 * Returns true if it died. (Not while falling: one going into the sea rings out.)
	 */
	bool CheckFallDeath();
	/** The block under its feet (a damageable one; the ground is none). */
	AEFPDamageableBody* BodyUnderFeet() const;
	bool bFootingKnown = false;
	double StandLowZ = 0.0;
	TWeakObjectPtr<AEFPDamageableBody> Floor;
	double FloorZ0 = 0.0;
	bool bHadFloor = false;
	bool bFloorLost = false;
	bool bFellToDeath = false;

	ETargetKind Kind = ETargetKind::Grunt;
	int32 DirectHits = 0;
	int32 HitsToBreak = 1;
	bool bCountsBlows = false;
	int32 HitsTaken = 0;
	double ShrugUntil = -1.0;
	/** A weak point that takes more than one blow: true when this blow (that much) was dealt with here. */
	bool HandleCountedBlow(float Amount, const FVector& Direction);
	bool bRangOut = false;
	/** Set while crushing or blasting lets damage past the armour. */
	bool bAllowThrough = false;
};
