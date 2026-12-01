// The playable characters' own lights (the user, 2026-11-24: "like Genshin's characters, always lit so they look
// pretty"): a three-light rig that follows the camera, so a face is lit the same flattering way whatever the sun
// does - a warm key from above the camera to its right, a soft fill from its lower left, and a cool rim from behind
// the subject that rings the edges. Directional, shadowless (no hair or hand shadow across a face), on lighting
// channel 1 only, which only the playable characters (and their swords) take (Receive): the scenery and the villains
// see none of it. No bounce (indirect 0), no fog scatter. Numbers in EFPTuning Char*.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPCharacterLights.generated.h"

class UDirectionalLightComponent;
class UPrimitiveComponent;

UCLASS()
class FAPROJECT_API AEFPCharacterLights : public AActor
{
	GENERATED_BODY()

public:
	AEFPCharacterLights();
	virtual void Tick(float DeltaSeconds) override;

	/** Puts a primitive on the rig's channel (keeping channel 0, the world's lights). */
	static void Receive(UPrimitiveComponent* C);

	/** Where each light comes from (unit, toward the light) for a camera looking along View. */
	static void Directions(const FRotator& View, FVector& OutKey, FVector& OutFill, FVector& OutRim);

private:
	UDirectionalLightComponent* MakeLight(const TCHAR* Name, const FLinearColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> Key;
	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> Fill;
	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> Rim;
};
