// A box block. Mass = volume × density; breaks into pooled debris. Optionally a kinematic mover (boss armour).

#pragma once

#include "CoreMinimal.h"
#include "Destruction/EFPDamageableBody.h"
#include "Core/ConvexSlicer.h"
#include "Stage/EFPStageData.h"
#include "EFPBlock.generated.h"

class UStaticMeshComponent;

UCLASS()
class FAPROJECT_API AEFPBlock : public AEFPDamageableBody
{
	GENERATED_BODY()

public:
	AEFPBlock(const FObjectInitializer& ObjectInitializer);

	/**
	 * Call between SpawnActorDeferred and FinishSpawning. Size is the Unity size in metres (mass comes from it);
	 * the visible size comes from the spawn transform's scale, EFP::SizeToScale(Size).
	 */
	void Init(EBlockMaterial InMaterial, const FVector& InSizeM);
	/** Slides the block along a world axis (Unreal axes): start + axis × amplitude(m) × sin(2π(t/period + phase)). */
	void SetMover(const FVector& AxisUE, float AmplitudeM, float Period, float Phase);
	/** A mover's middle and axis moved (a boss turning to face the sortie); its timing goes on unchanged. */
	void SetMoverFrame(const FVector& OriginUE, const FVector& AxisUE);
	bool IsMover() const { return bMover; }
	/** Where a mover is along its axis (m off its middle) at that world time. */
	float MoverOffsetAt(double WorldTime) const;
	float GetMoverAmplitudeM() const { return MoverAmplitude; }
	float GetMoverPeriod() const { return MoverPeriod; }
	FVector GetMoverOrigin() const { return MoverOrigin; }
	FVector GetMoverAxis() const { return MoverAxis; }
	/** What the scout screen calls a mover ("가슴 장갑"); set before FinishSpawning. */
	void SetMoverLabel(const FString& InLabel) { MoverLabel = InLabel; }
	const FString& GetMoverLabel() const { return MoverLabel; }
	/** A boss's guard (its club, AEFPBossClub): never breaks, can't be cut, stops a kick or a blade dead. */
	virtual bool IsGuard() const { return false; }

	/** The block's solid in world space (cm): what a katana cut splits. */
	virtual FEFPPolyhedron WorldHull() const;

	EBlockMaterial GetMaterialKind() const { return Material; }
	/** Unity size in metres. */
	FVector GetSizeM() const { return SizeM; }
	/** Marks a support the player is meant to hit (call before FinishSpawning): it wears a hazard band. */
	void SetKeyMark(bool bInKey) { bKey = bInKey; }
	bool IsKeyMarked() const { return bKey; }
	/**
	 * What the block looks like: kit pieces fitted to its box, tiled when it is long (the box itself is hidden; it
	 * still collides). GetLook is the first piece.
	 */
	UStaticMeshComponent* GetLook() const { return Looks.Num() > 0 ? Looks[0].Get() : nullptr; }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetLooks() const { return Looks; }
	/** Painted trim on top of the look (the hazard band). */
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetTrims() const { return Trims; }
	/**
	 * How the block sits in the structure and what hangs on it (call before FinishSpawning). Region 1's timber is
	 * drawn as a frame from it: girders and joists under a deck's planks, knee braces from a post up to what it
	 * carries, a ladder.
	 */
	void SetFraming(const FEFPFraming& InFraming, const TArray<FEFPDressDef>& InDress) { Framing = InFraming; DressDefs = InDress; }
	/**
	 * Look-only parts that reach beyond the block's own box (knee braces, a ladder): they never collide, go where the
	 * block goes and go when it goes; a cut does not split them (they are not part of GatherWorldLook).
	 */
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetDress() const { return Dress; }

	/**
	 * The look in world space, for a cut to split for real (EFPLookMesh). False when the look is not all cuttable
	 * kit (open panels, windows, crates) or there is none: the parts then show the flat-coloured cut box.
	 */
	virtual bool GatherWorldLook(TArray<struct FEFPLookSection>& Out) const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float InitialDurability() const override;
	virtual float ImpulseThreshold() const override;
	virtual void OnBreak(const FVector& HitDirection) override;

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Looks;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Trims;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Dress;
	void BuildLook();
	/** Fits Kit, turned by Rot, to the box SizeCm around CenterCm (both in the block's own frame, cm, unscaled). */
	UStaticMeshComponent* AddPiece(class UStaticMesh* Kit, const FRotator& Rot, const FVector& CenterCm, const FVector& SizeCm,
		TArray<TObjectPtr<UStaticMeshComponent>>& Into);
	/** Kit tiled over the block's flat box in cells about TileCm across, each one fitted to its cell. */
	void TileLook(class UStaticMesh* Kit, const FRotator& Rot, const FVector& BoxCm, double TileCm);
	/** The same over one layer of the box (its middle at ZCm, HeightCm thick); bTurnOdd turns every other tile half round. */
	void TileLayer(class UStaticMesh* Kit, const FRotator& Rot, const FVector& BoxCm, double TileCm, double ZCm, double HeightCm, bool bTurnOdd);
	/** Kit turned any way round, its own axes scaled to KitSizeCm, its middle at CenterCm (the block's frame, cm). */
	UStaticMeshComponent* AddOriented(class UStaticMesh* Kit, const FQuat& Rot, const FVector& CenterCm, const FVector& KitSizeCm,
		TArray<TObjectPtr<UStaticMeshComponent>>& Into);
	/** A single log from one point to another (the block's frame, cm), ThickCm through; spliced when long. */
	void AddLog(const FVector& FromCm, const FVector& ToCm, double ThickCm, TArray<TObjectPtr<UStaticMeshComponent>>& Into);
	/** A log bundle lying along the box's longer side (a girder). */
	void AddBeam(const FVector& BoxCm);
	/** The frame under an island deck or slab, DepthCm deep at the bottom of the box: rim, girders over the posts, joists. */
	void AddFloorFrame(const FVector& BoxCm, double DepthCm);
	/** Island stone: rocks on a log frame (a slab), or a log crib filled with rock (anything thicker). */
	void BuildIslandStone(const FVector& BoxCm, bool bFlat);
	/** Knee braces (a post) and whatever the stage hung on the block (ladders). */
	void BuildDress(const FVector& BoxCm, bool bPost);
	void AddKeyBand(const FVector& BoxCm);
	/** Region 1 (the desert island) dresses stone in rocks and wood decks in island planks. */
	bool OnIsland() const;

	EBlockMaterial Material = EBlockMaterial::Wood;
	FVector SizeM = FVector::OneVector;
	bool bKey = false;
	FEFPFraming Framing;
	TArray<FEFPDressDef> DressDefs;

	bool bMover = false;
	FVector MoverOrigin = FVector::ZeroVector;
	FVector MoverAxis = FVector::ForwardVector;
	float MoverAmplitude = 0.f;
	float MoverPeriod = 1.f;
	float MoverPhase = 0.f;
	double MoverStart = 0.0;
	FString MoverLabel;
};
