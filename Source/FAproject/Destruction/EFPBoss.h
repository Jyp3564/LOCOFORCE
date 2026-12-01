// A boss model standing in its stage (2026-11-25: 1-5's Demon Bull, PolyReady's free sample brought over from
// NobleThief with the 31 clips retargeted onto it there). The user's rules for it (2026-11-26; the day before, both
// blows were the head's): its weak points are its head and its weapon, one blow each in either order; the part that
// is struck vanishes and the demon suffers for it - at a loss without its head, nursing its hand on one knee without
// its weapon - and with both gone it goes down. What guards the head is the demon swinging its club before its face.
//  - The parts: the model comes as three meshes on one skeleton (Tools/Boss/make_demon_parts.py: body, head, weapon),
//    the head's and the weapon's on the body's pose. A part is taken off by hiding its mesh.
//  - The weak points: the stage's two marked bOnBoss / bBossWeapon, kept on the head bone and the haft every frame.
//  - The club: the stage's bBossClub block (AEFPBossClub), laid along the flail's haft: it stops a kick or a blade, and
//    what it stops breaks the weapon. Its mover numbers stay what the scout screen's phase bar and the tests read:
//    MoverOffsetAt is how far off the head's middle the haft passes, sideways - the haft is turned about the way the
//    demon faces, through the grip, to pass that far off.
//  - The mark (the user: the Melee Weapon Aura VFX pack in place of the HUD's brackets): the pack's overlay worn by
//    the head and the weapon in three layers (streaks on the skin, a halo, flames) - amber while both are whole, red on the one left
//    (the "EFP|Aura" properties below, edited in /Game/EFP/Boss/BP_EFP_DemonBull, which the stage spawns).
//  - The body: capsules on the Ground layer along its bones (a kick that misses the weak points stops on it).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Destruction/EFPBlock.h"
#include "Stage/EFPStageData.h"
#include "EFPBoss.generated.h"

class AEFPStage;
class AEFPTarget;
class AEFPDamageableBody;
class UCapsuleComponent;
class USkeletalMeshComponent;
class UEFPBossAnimInstance;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/** The boss's club: a guard that stops a kick or a blade, placed by its boss every frame. Since 2026-11-26 it is the
 *  weapon's weak point too: the kick or blade that stops on it breaks the weapon (SetWeakPoint). */
UCLASS()
class FAPROJECT_API AEFPBossClub : public AEFPBlock
{
	GENERATED_BODY()

public:
	AEFPBossClub(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

	virtual bool IsGuard() const override { return true; }
	/** Where the boss holds it now (world). */
	void PlaceAt(const FVector& Center, const FQuat& Rotation);
	/** Its middle when it is straight before the head and the way it swings off it (the scout bar's frame). */
	void SetRestFrame(const FVector& Middle, const FVector& Sideways);
	/** The boss went down: no guard any more (no collision, no phase bar). */
	void Retire();
	bool IsRetired() const { return bRetired; }
	/** The weapon's weak point it stands for: what strikes the club strikes that. */
	void SetWeakPoint(AEFPTarget* InWeak) { Weak = InWeak; }
	/** A blade stopped on it (the katana): the weapon takes the cut. */
	void StruckByBlade(const FVector& Direction);

	virtual void ApplyDamage(float Amount, const FVector& Direction) override {}
	virtual void ApplyAreaDamage(float Amount, const FVector& Direction, bool bBlast) override {}
	/** The kick stops on it, whatever its power - and breaks the weapon. */
	virtual float ReceiveKick(float Power, const FVector& Direction) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnImpact(float Total, float AlreadyCounted) override {}

private:
	bool bRetired = false;
	TWeakObjectPtr<AEFPTarget> Weak;
};

UCLASS(Blueprintable)
class FAPROJECT_API AEFPBoss : public AActor
{
	GENERATED_BODY()

public:
	AEFPBoss();

	/** Call right after spawning: the model, and the head, the weapon and the club the stage made for it. */
	void Setup(AEFPStage* InStage, EEFPBossModel InModel, AEFPTarget* InHead, AEFPTarget* InWeapon, AEFPBossClub* InClub);

	USkeletalMeshComponent* GetBody() const { return Body; }
	UEFPBossAnimInstance* GetBossAnim() const;
	AEFPTarget* GetHead() const { return Head.Get(); }
	AEFPTarget* GetWeapon() const { return Weapon.Get(); }
	AEFPBossClub* GetClub() const { return Club.Get(); }
	/** Both its weak points were broken: it is going down. */
	bool IsDown() const { return bDown; }
	/** The head's middle now (world). */
	FVector GetHeadCenter() const;
	/** Puts the head, the club and the body's capsules where the model is now (the stage turned it: AEFPStage::SetFacing). */
	void PlaceParts() { UpdateGuard(0.f); UpdateColliders(); }

	/** A weak point's part of the model: its own mesh on the body's pose, wearing the aura; gone when it is broken. */
	enum EPart { PartHead, PartWeapon, NumParts };
	USkeletalMeshComponent* GetPartMesh(EPart P) const { return Parts[P].Mesh; }
	/** Whether the part is still on the model (seen, glowing). */
	bool IsPartShown(EPart P) const;
	/** How hurt its auras read: 0 both parts whole (amber) .. 1 one left (red). */
	float GetAuraHurt() const { return (bHeadLost || bWeaponLost) && !bDown ? 1.f : 0.f; }
	bool HasLostHead() const { return bHeadLost; }
	bool HasLostWeapon() const { return bWeaponLost; }
	/** The club's turn off straight before the head now (deg). */
	float GetClubAngleDeg() const { return FMath::RadiansToDegrees(ClubAngle); }
	/** How far apart in the face's plane the head's middle and the haft pass when it is turned by Angle (m). */
	static float HeadToGripM();

	// The Demon Bull's numbers (mesh space: cm before the model's scale, the demon facing +Y, its left +X, up +Z).
	/** The model's scale over its asset (imported at NobleThief's 0.07): 17 m to the horn tips, the head 10.5 m up. */
	static constexpr float ModelScale = 3.5f;
	/** The head's middle: this far from the head bone to the crown bone, and this far on before the face. */
	static constexpr float HeadUpShare = 0.5f;
	static constexpr float HeadForwardCm = 10.f;
	/** Where the grip is from the head's middle: low on the right before the chest (reachable: the arm is 181 cm), far
	 *  enough out that the haft passes 2.6 m before the head's middle - a kick from the front meets it first. */
	static FVector GripFromHead() { return FVector(-45.f, 30.f, -75.f); }
	/** How far the haft leans forward over its height (so it passes before the face, not through the snout). */
	static constexpr float ClubLean = 0.5f;
	/** The haft below and above the grip as the model has it (182 cm, butt to top), and drawn this much longer about the
	 *  grip: at 1.4 it reaches a good way past the head (8.9 m in all), a club that reads at the boss's size. */
	static constexpr float HaftBelowGripCm = 66.f;
	static constexpr float HaftAboveGripCm = 116.f;
	static constexpr float HaftScale = 1.4f;
	/** The flinch on a blow that takes a part off: up, held, then back down (s). */
	static constexpr float FlinchRise = 0.1f;
	static constexpr float FlinchHold = 0.15f;
	static constexpr float FlinchFall = 0.9f;
	/** Its head gone: at a loss - it gropes for it and casts about - this long in full, then eases to a lasting unease. */
	static constexpr float FlusterIn = 0.25f;
	static constexpr float FlusterHold = 3.5f;
	static constexpr float FlusterEase = 1.2f;
	static constexpr float FlusterRest = 0.35f;
	/** Its weapon gone: it lets go and nurses the hand, down on a knee a little; then it gets up again. */
	static constexpr float PainIn = 0.3f;
	static constexpr float PainHold = 3.f;
	static constexpr float PainEase = 1.f;
	static constexpr float GuardDropTime = 0.2f;
	/** Dying, after the model's own "Dead" (the asset's showcase video; 2026-11-26, the user): it rears for RearTime,
	 *  folds forward onto its knees from FoldAt over FoldTime, and its two back horns come off at HornOffAt (the right
	 *  one HornStagger later), dropping to the ground before it over HornFallTime. */
	static constexpr float RearTime = 0.9f;
	static constexpr float FoldAt = 0.65f;
	static constexpr float FoldTime = 1.1f;
	static constexpr float HornOffAt = 1.f;
	static constexpr float HornStagger = 0.16f;
	static constexpr float HornFallTime = 0.8f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void UpdateGuard(float Dt);
	void UpdateColliders();
	void StepChain(float Dt, const FVector& Top);
	void HandleHeadBroken(AEFPDamageableBody* B);
	void HandleWeaponBroken(AEFPDamageableBody* B);
	/** A part was struck off: it vanishes with its aura, the body jolts; with both gone the demon goes down. */
	void LosePart(EPart P);
	/** The head's middle now in mesh space. */
	FVector HeadCenterCS() const;
	void StartAuras();
	void UpdateAuras(double Now);
	/** The parts on the body's pose, wearing the overlay in the colour for Hurt (0 whole .. 1 one left) times Glow; the
	 *  two copies round it likewise. Run in the Blueprint editor too (OnConstruction), so the look is what is seen there. */
	void DressParts(float Hurt, float Glow, float Flash);

	/** A weak point's part: its mesh and the pack's overlay it wears, and the two swollen copies of it that glow round
	 *  it (halo, flames) - each material a dynamic instance, for the colour. */
	struct FPart
	{
		TObjectPtr<USkeletalMeshComponent> Mesh;
		TObjectPtr<UMaterialInstanceDynamic> Overlay;
		TObjectPtr<USkeletalMeshComponent> Shells[2];
		TObjectPtr<UMaterialInstanceDynamic> ShellMats[2];
	};
	FPart Parts[NumParts];
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> PartRefs; // (keeps the overlays' instances alive: FPart is not a reflected struct)

public:
	// ----- What BP_EFP_DemonBull (/Game/EFP/Boss) edits: the weak points' look (2026-11-26, the user: to change the VFX
	// while looking at it). The stage spawns that Blueprint; these are its defaults. -----
	/** The head and the weapon: their own meshes on the body's pose (taken off when struck). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> HeadMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> WeaponMesh;
	/** Copies of each part drawn round it, in the aura's materials only: the halo close to the skin, the flames further
	 *  out (2026-11-26, the user: the pack's effect made showy; the sparks it had were taken off as out of place). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> HeadHalo;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> HeadFlames;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> WeaponHalo;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "EFP|Parts")
	TObjectPtr<USkeletalMeshComponent> WeaponFlames;
	/** The overlay both parts wear (an instance of M_EFP_WeakPointOverlay: its "Aura Color" is set from the colours below). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura")
	TObjectPtr<UMaterialInterface> AuraOverlay;
	/** While both parts are whole / on the one that is left. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (HideAlphaChannel))
	FLinearColor AuraColor = FLinearColor(1.f, 0.3f, 0.02f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (HideAlphaChannel))
	FLinearColor AuraHurtColor = FLinearColor(1.f, 0.05f, 0.02f);
	/** Brightness over the overlay's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraGlow = 1.6f;
	/** The beat: how much of the brightness it swings by, and how many times a second - whole, then hurt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0", ClampMax = "1"))
	float AuraPulse = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraPulseHz = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0", ClampMax = "1"))
	float AuraHurtPulse = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraHurtPulseHz = 2.2f;
	/** White-hot on a blow, back to its colour over this long (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraFlashTime = 0.35f;
	/** The halo: the material of the copy swollen a little round each part (its "WPO" is how far out, its rim is what
	 *  glows), and its brightness. None: no halo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura")
	TObjectPtr<UMaterialInterface> AuraHalo;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraHaloGlow = 1.f;
	/** The flames: the material of the copy swollen further out, torn into tongues by the pack's noise, and its
	 *  brightness. None: no flames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura")
	TObjectPtr<UMaterialInterface> AuraFlames;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0"))
	float AuraFlamesGlow = 1.f;
	/** The flames run hotter than the rest: this far toward this colour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (HideAlphaChannel))
	FLinearColor AuraHotColor = FLinearColor(1.f, 0.75f, 0.2f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EFP|Aura", meta = (ClampMin = "0", ClampMax = "1"))
	float AuraHotMix = 0.5f;	/** In the Blueprint editor only: show the hurt (one part left) look instead of the whole one. */
	UPROPERTY(EditAnywhere, Category = "EFP|Aura")
	bool bPreviewHurt = false;

	virtual void OnConstruction(const FTransform& Transform) override;

private:

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCapsuleComponent>> Colliders;
	struct FSegment { FName From, To; float RadiusCm; };
	TArray<FSegment> Segments;

	UPROPERTY(Transient)
	TObjectPtr<AEFPStage> Stage;
	EEFPBossModel Model = EEFPBossModel::None;
	TWeakObjectPtr<AEFPTarget> Head;
	TWeakObjectPtr<AEFPTarget> Weapon;
	TWeakObjectPtr<AEFPBossClub> Club;
	bool bHeadLost = false;
	bool bWeaponLost = false;
	double HeadLostAt = -100.0;
	double WeaponLostAt = -100.0;
	bool bDown = false;
	double DownAt = 0.0;
	double HitAt = -100.0;
	FVector HitDirCS = FVector::ZeroVector;
	float ClubAngle = 0.f;
	FVector LastHeadCS = FVector::ZeroVector;
	bool bHeadKnown = false;
	/** -EFPBossDebug: the club's box and the head's orb shown (to line them up with the model). */
	bool bDebug = false;
	/** The back horns as they came off [left, right] (mesh space): from where, and whether yet. */
	bool bHornOff[2] = { false, false };
	FVector HornFrom[2];
	FQuat HornFromRot[2];
	void UpdateDying(double Now);
	/** -EFPBossBlows: the next one due. */
	int32 NextBlow = 0;

	// The flail's chain, a rope stepped here (mesh space, cm): joint 0 is the haft's top.
	FVector Rope[6];
	FVector RopeWas[6];
	bool bRopeStarted = false;
};
