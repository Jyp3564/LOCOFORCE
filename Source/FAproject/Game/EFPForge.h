// The upgrade scene (the user, 2026-11-26): on the result screen's 강화 button the camera goes to the launch deck and
// an anvil and the 강화 NPC pop onto it ("펑"). The shot follows the user's reference (an MMO's 강화 screen): close on
// the anvil, looking down at it at a slant, the camera a little tilted; the weapon lies on the anvil low in the middle
// of the frame, its blade to the right; the NPC stands behind the anvil at the top middle (where the reference floats
// its information board: no board here) and her hammer comes in from the right. The higher the weapon's level, the
// closer the camera. The katana is laid on the anvil; for the kick the character puts her foot on it. Each 강화 she
// strikes twice ("깡깡").
//  - the anvil: the user's low-poly anvil (/Game/EFP/Forge/SM_Anvil);
//  - the NPC: Fab's Mechanic Girl (SK_MechanicGirl_01, the user's pick) in her pack's idle, the hammer arm by
//    UEFPForgeNpcAnimInstance; the hammer: FEFPTuning ForgeHammerMesh - the new Melee Weapon Aura pack's demo maul
//    (the user, 2026-11-26).
//
// The camera (AEFPCameraManager, EEFPShot::Forge) is GetCamera; AEFPGameMode runs the phase (EEFPFlowState::Upgrade)
// and lays the weapon or the foot where KatanaRest / FootRest say; the HUD draws the panel (AEFPHUD::DrawUpgrade).
//
// Actor frame = the rail's (X toward the island, Y right, Z up, origin at the rail start on the deck top): attached to
// the rail, so it rides the train. Numbers: FEFPTuning Forge*.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPForge.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;

UCLASS()
class FAPROJECT_API AEFPForge : public AActor
{
	GENERATED_BODY()

public:
	AEFPForge();

	/** Builds the anvil and the NPC (once) and pops them in from nothing. */
	void Pop();
	/** Where the camera looks from / at, Fov in the camera manager's terms. */
	void GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const;
	/** The level of the weapon on the anvil (the camera comes closer the higher it is). */
	void SetLevel(int32 InLevel) { Level = InLevel; }
	/** Two strikes of the hammer now (a 강화). */
	void Strike();
	int32 GetStrikes() const { return Strikes; }
	/** Where the katana lies on the anvil (world; the sword mesh's own frame: +X its blade). */
	FTransform KatanaRest() const;
	/** Where the kicking foot rests on the anvil (world point), and where the character stands for it, facing. */
	FVector FootRest() const;
	FTransform KickerStand() const;
	/** The body's own transform where the user placed it (FEFPTuning ForgeKickerAt / ForgeKickerRot; world). */
	FTransform KickerPlaced() const;
	/** 0..1 of the pop done (tests). */
	float GetPopDone() const;
	bool HasNpcBody() const;
	UStaticMeshComponent* GetAnvil() const { return Anvil; }
	USceneComponent* GetNpcSpot() const { return NpcSpot; }

	virtual void Tick(float DeltaSeconds) override;

private:
	void Build();
	/** The pop's scale at Since s into it (0 -> past 1 -> 1). */
	static float PopScale(float Since);
	/** The anvil's top middle (rail frame, cm). */
	FVector AnvilTop() const;
	void UpdateHammer(double Now);
	/** Where the hammer's head lands on the anvil (rail frame, cm). */
	FVector StrikePoint() const;
	/** Strike N (0 / 1) has landed: its sound, sparks and ring. */
	void Clank(int32 N);
	UPROPERTY()
	TObjectPtr<class UNiagaraSystem> HitSystem;
	UPROPERTY()
	TObjectPtr<class USoundBase> StrikeSound;
	UPROPERTY()
	TObjectPtr<class USoundBase> StrikeLowSound;
	UPROPERTY()
	TObjectPtr<class USoundBase> StrikeThudSound;

	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Anvil;
	/** What the anvil stands on (FEFPTuning ForgeStand*). */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Stand;
	FVector StandSpot = FVector::ZeroVector;
	FVector StandFoot = FVector::ZeroVector;
	FVector StandScale = FVector::OneVector;
	/** Where the NPC stands, facing the camera over the anvil (kept with or without a body). */
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USceneComponent> NpcSpot;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<USkeletalMeshComponent> Npc;
	UPROPERTY(VisibleAnywhere, Category = "EFP")
	TObjectPtr<UStaticMeshComponent> Hammer;
	bool bBuilt = false;
	double PopStart = -100.0; // real s
	FVector AnvilScale = FVector::OneVector;
	FVector AnvilSpot = FVector::ZeroVector;
	FVector AnvilFoot = FVector::ZeroVector;
	float AnvilHeight = 60.f; // cm
	int32 Level = 0;
	double StrikeStart = -100.0; // real s
	int32 Strikes = 0;
	int32 StrikeSounds = 0;
	/** The sparks of a clank (FEFPTuning ForgeSparks*), where the hammer's head came down. */
	void Sparks();
	struct FSparks { TWeakObjectPtr<class UNiagaraComponent> Fx; double StopAt = 0.0; };
	TArray<FSparks> SparksOut;
	UPROPERTY()
	TObjectPtr<class UNiagaraSystem> SparksSystem;
	int32 SparksCount = 0;

public:
	int32 GetSparksCount() const { return SparksCount; }
};
