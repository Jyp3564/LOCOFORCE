// The character select before the game (the user, 2026-11-24; moved into the train's last car 2026-11-29): the
// selectable characters (EFPAssets::SelectableCharacter - Grandma and RyuPerf; Ryu is out of the select) sit in the
// lounge of the presidential coach (AEFPTrain car 3, FEFPCoachLounge) on the pack's own yellow armchairs, the row
// under the windows, seen square on from the other wall like a subway car photographed across its aisle (the user's
// reference). The round desk and the chairs on the camera's side are hidden meanwhile. Nobody carries a weapon here.
//
// Nobody is picked at first: the wide shot of the bench, each sitting her own way (AS_Sit_Idle). Picking one moves
// the camera in on her and she shows who she is (AS_Sit_Show: Grandma thumps the small of her back with her right
// fist, RyuPerf dances in her seat); the other goes on sitting. Nothing glows (no effects on characters; and like the
// trooper in play they are left out of the anime look, EFP::PlayerStencil).
//
// The camera (AEFPCameraManager, EEFPShot::Select) is GetCamera; the HUD (AEFPHUD::DrawSelect) writes the names and
// takes clicks on the bodies. AEFPGameMode runs the phase (EEFPFlowState::Select).
//
// Actor frame = the carriage pivot's (X the train's forward, Y its right, Z up; origin at the car's middle on the
// centreline, AEFPTrain::RailBelowCm over the rail): attached to it, so it rides the train.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/EFPBlink.h"
#include "EFPCharacterSelect.generated.h"

class USkeletalMeshComponent;
class UPointLightComponent;

UCLASS()
class FAPROJECT_API AEFPCharacterSelect : public AActor
{
	GENERATED_BODY()

public:
	AEFPCharacterSelect();

	/** One body per selectable character, each on her seat. */
	void Build();
	/** Slot: which of the selectable ones (EFPAssets::SelectableCharacter); INDEX_NONE: nobody, the wide shot. */
	void SetPicked(int32 Slot);
	int32 GetPicked() const { return Picked; }
	int32 Num() const { return Bodies.Num(); }
	USkeletalMeshComponent* GetBody(int32 Slot) const { return Bodies.IsValidIndex(Slot) ? Bodies[Slot] : nullptr; }
	/** The floor in front of a body's seat (world): where the wide shot writes her name. */
	FVector GetFeet(int32 Slot) const;
	/** The camera now: where, looking where, Fov in the camera manager's terms. */
	void GetCamera(FVector& OutLocation, FQuat& OutRotation, float& OutFov) const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	/** Puts the lounge's desk and near chairs back. */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FVector SeatSpot(int32 Slot) const;
	void PlayStance(int32 Slot, bool bPicked);
	/** The shot on Slot (INDEX_NONE: the wide one), in the actor's frame. */
	void Shot(int32 Slot, FVector& OutAt, FVector& OutLook, float& OutFov) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Bodies;
	/** The car's lamps (the model's are only bright glass). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Lamps;
	/** Kept alive (the anim instances hold them by raw pointer). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UAnimSequence>> Clips;
	int32 Picked = INDEX_NONE;
	/** Each body's head height (the actor's frame), followed slowly. */
	TArray<double> HeadZ;
	/** Each body's blinking. */
	TArray<FEFPBlink> Blinks;
	/** The camera, easing from shot to shot (the actor's frame). */
	FVector CamAt = FVector::ZeroVector, CamLook = FVector::ZeroVector;
	float CamFov = 80.f;
	bool bCamSet = false;
	double LastReal = -1.0;
	/** Real time the picked one was picked (Grandma's wince follows her clip from there). */
	double PickedAt = 0.0;
	/** Grandma's face per slot: X the smug smile sitting tall, Y the wince when picked (eased toward their targets). */
	TArray<FVector2f> Faces;
};
