// Builds one stage's structure and backdrop around this actor (the structure anchor: ground top, player from -X)
// and reports what happens to it. Place one in the level, or let the game mode spawn it.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPStage.generated.h"

class AEFPDamageableBody;
class AEFPBlock;
class AEFPTarget;
class AEFPExplosive;
class AEFPDebrisPool;
class UStaticMeshComponent;
struct FEFPStageDef;
struct FEFPIslandDef;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPStageTarget, AEFPTarget*);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPStageBlock, AEFPBlock*);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnEFPStageExplosive, AEFPExplosive*);

UCLASS()
class FAPROJECT_API AEFPStage : public AActor
{
	GENERATED_BODY()

public:
	AEFPStage();

	/** Tears down whatever is built and builds stage Index (0-based, 0..9). */
	UFUNCTION(BlueprintCallable, Category = "EFP")
	void BuildStage(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "EFP")
	void ClearStage();

	UFUNCTION(BlueprintPure, Category = "EFP")
	int32 GetStageIndex() const { return StageIndex; }

	const FEFPStageDef* GetStageDef() const;

	/** Targets still alive. */
	UFUNCTION(BlueprintPure, Category = "EFP")
	int32 RemainingTargets() const;

	/** Every simulating body slower than the settle speed (kinematic and broken ones excluded). */
	bool AllBodiesSlow(float SpeedMS) const;

	/** True if any body has lost durability or broken since the stage was built. */
	bool AnyDamageTaken() const { return bAnyDamage || CountDamaged() > 0; }

	AEFPDebrisPool* GetDebris() const { return Debris; }
	/** Takes in a body made during play (a cut piece): tracked, scored and cleared like the rest. */
	void AdoptBody(AEFPDamageableBody* B);
	const TArray<TObjectPtr<AEFPDamageableBody>>& GetBodies() const { return Bodies; }
	/** The boss model standing in the stage (1-5's Demon Bull), if any. */
	class AEFPBoss* GetBoss() const { return Boss; }
	/** How many collapse rumbles played (tests: audio is off headless). */
	int32 GetCollapseCount() const { return CollapseCount; }
	/** Kills that came close after one another, before the last one (0: it stood alone; tests). */
	int32 GetKillChain() const { return KillChain; }

	/** Unity spec position (m, relative to the anchor) -> world. */
	FVector SpecToWorld(const FVector& UnityM) const;

	// --- A structure that turns to face the sortie (stage data bFacesSortie: 1-5's kaiju) ---
	bool TurnsToFace() const;
	/** The level design doc's bearing (0 = the default front, -Z; 90 = +X) the structure faces now. */
	float GetFacingDeg() const { return FacingDeg; }
	/** Turns the structure to face that bearing at once: its statics, targets and movers turn about the anchor. */
	void SetFacing(float DocBearingDeg);
	/** Turns towards that bearing by at most RateDegPerSec × Dt. */
	void TurnToward(float DocBearingDeg, float Dt, float RateDegPerSec);
	/** A spec point of the stage data where it is with the structure turned as it is now (about the anchor's up). */
	FVector FacingToSpec(const FVector& UnityM) const;
	/** The doc's bearing for a train bearing yaw (Unreal yaw from the anchor out to the train): 180 - yaw. */
	static float DocBearingOfYaw(float YawDeg) { return FMath::UnwindDegrees(180.f - YawDeg); }

	/** Painted work zone (stages with bZone): spec (x, z) extent of everything in the stage plus this margin - over all
	 *  its islands (the camera and the map frame it all). */
	static FBox2D ZoneBounds(const FEFPStageDef& S);
	/** The zones painted: one round what stands on each island (everything goes to the island nearest it). */
	static TArray<FBox2D> ZoneBoxes(const FEFPStageDef& S);
	/** The stage's islands (its own, or the one big island). */
	static TArray<FEFPIslandDef> IslandsOf(const FEFPStageDef& S);
	static constexpr float ZoneMarginM = 2.f;

	/**
	 * The desert island (region 1): ground height (spec y, m) at spec (x, z). Flat at 0 within IslandFlatM of the
	 * centre, then a sand beach down into the sea (y -2 about 12 m further, wobbling round the coast), on to -7.5.
	 */
	static float IslandHeightM(float XM, float ZM);
	/** The same over a stage's islands: the highest of them there. */
	static float GroundHeightM(const FEFPStageDef& S, float XM, float ZM);
	/** One island's ground height at (x, z). */
	static float IslandHeightM(const FEFPIslandDef& I, float XM, float ZM);
	static constexpr float IslandFlatM = 30.f;

	FOnEFPStageTarget OnTargetKilled;
	/** A blow that counted on a weak point taking more than one, short of breaking it (1-5's head: the first). */
	FOnEFPStageTarget OnWeakPointHit;
	FOnEFPStageTarget OnBonusKill;
	FOnEFPStageTarget OnRingOut;
	FOnEFPStageBlock OnBlockBroken;
	FOnEFPStageExplosive OnExplosion;

	/** Build this stage on BeginPlay (-1: build nothing, the game mode decides). */
	UPROPERTY(EditAnywhere, Category = "EFP")
	int32 BuildOnBeginPlay = -1;

protected:
	virtual void BeginPlay() override;

private:
	void BuildBackdrop(const FEFPStageDef& S);
	/** One sand island (Index 0 is named "Island", the rest "Island_<n>") and its palms, rocks and bushes. */
	void BuildIsland(const FEFPStageDef& S, int32 Index);
	/** Scenery mesh without collision, standing at spec (x, z) on the ground there (m), sunk by SinkM. */
	UStaticMeshComponent* AddProp(const FString& Name, class UStaticMesh* Mesh, float XM, float ZM, float YawDeg, float Scale,
		float SinkM = 0.f, float TiltDeg = 0.f);
	void PaintZone(const FEFPStageDef& S);
	void PaintZoneBox(const FBox2D& B, const FString& Suffix);
	UStaticMeshComponent* AddBox(const FString& Name, const FVector& CenterM, const FVector& SizeM, const FLinearColor& Color,
		bool bCollision, bool bVisible = true, class UStaticMesh* Mesh = nullptr, bool bMovable = false);
	UStaticMeshComponent* AddCylinder(const FString& Name, const FVector& CenterM, float DiameterM, float HeightM,
		const FLinearColor& Color, bool bCollision);
	void Track(AEFPDamageableBody* B);
	void HandleBroken(AEFPDamageableBody* B);
	/** A break's sound (material break, kill, blast) and, with many breaks at once, the collapse rumble. */
	void SoundBreak(const AEFPDamageableBody* B);
	int32 CountDamaged() const;
	TArray<double> RecentBreaks; // real s of the last breaks (CollapseWindow)
	double LastCollapse = -1e9;
	double LastKillAt = -1e9;    // real s of the last kill, and how many came close after one another before it
	int32 KillChain = 0;         // (the kill's sound climbs with it, KillChainPitch)

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEFPDamageableBody>> Bodies;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> SceneryComps;

	UPROPERTY(Transient)
	TObjectPtr<AEFPDebrisPool> Debris;

	UPROPERTY(Transient)
	TObjectPtr<class AEFPBoss> Boss;

	int32 StageIndex = -1;
	bool bAnyDamage = false;
	int32 CollapseCount = 0;

	/** What turns with the facing: a static's component, or a body; where the stage data has it (spec m). */
	struct FFacingPart
	{
		TWeakObjectPtr<USceneComponent> Comp;
		TWeakObjectPtr<AActor> Actor;
		FVector BaseCenter = FVector::ZeroVector;
		FVector BaseAxis = FVector::ZeroVector;
	};
	TArray<FFacingPart> FacingParts;
	float FacingDeg = 0.f;
};
