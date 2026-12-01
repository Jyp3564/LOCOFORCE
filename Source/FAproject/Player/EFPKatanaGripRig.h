// The trooper with the katana in hand, for setting the grip by hand (the user, 2026-11-24): the body, the sword hung
// from the skeleton's KatanaGrip socket - the very socket the game hangs it from - and a pose to see it in, frozen or
// playing, the right hand closed into the fist the game closes it into. Placed as BP_KatanaGripRig in EFP_KatanaGrip
// (-run=EFPMakeKatanaGrip). Move the socket in SK_Tester's skeleton editor (the katana is pinned to it there too) and
// every rig and the game follow.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPKatanaGripRig.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UAnimSequence;

UCLASS()
class FAPROJECT_API AEFPKatanaGripRig : public AActor
{
	GENERATED_BODY()

public:
	AEFPKatanaGripRig();

	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grip")
	TObjectPtr<USkeletalMeshComponent> Body;
	/** The sword, on the KatanaGrip socket (at the socket itself: no offset of its own). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grip")
	TObjectPtr<UStaticMeshComponent> Katana;

	/** The pose to see the grip in (default: the katana stance). Any clip in /Game/EFP/Anims/Trooper. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip")
	TObjectPtr<UAnimSequence> PreviewAnim;
	/** Where in it (s), unless it plays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip", meta = (ClampMin = "0"))
	float PreviewTime = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip")
	bool bPlay = false;
	/** The right hand's fingers closed round the grip as in the game (the katana stance's fist over the pose). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip")
	bool bFist = true;
};
