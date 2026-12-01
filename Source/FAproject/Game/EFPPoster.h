// Dev: the cover picture (the user, 2026-12-01: the katana leap against the clouds, the grandmother in it too and the
// train, "영화 포스터처럼"). -EFPPoster stages it in the running game and holds the camera on it; -EFPShots takes it.
//  - the camera rides the train: -EFPPosterCam=fwd,right,up,yaw,pitch,roll,fov - where it is from the train's second
//    car (m, the train's own forward / right / up) and how it is turned from the train's forward (deg);
//  - the figures hang in front of the camera, in the camera's own frame:
//    -EFPPosterFig=Character:Clip:Time:fwd,right,up:pitch,yaw,roll:Weapon[:Scale];... (m; yaw 180 faces the camera;
//    Weapon Katana puts the sword in the hand). The clips are the character's own (/Game/EFP/Anims/<Character>).
// Nothing here runs in the shipped game.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPPoster.generated.h"

class AEFPTrain;
class USkeletalMeshComponent;
class UStaticMeshComponent;

UCLASS()
class FAPROJECT_API AEFPPosterScene : public AActor
{
	GENERATED_BODY()

public:
	AEFPPosterScene();
	void Build(AEFPTrain* InTrain);
	virtual void Tick(float DeltaSeconds) override;

	/** The poster's camera, if a poster is staged in World. */
	static bool Pov(const UWorld* World, FVector& OutLocation, FQuat& OutRotation, float& OutFov);

private:
	struct FFigure
	{
		TObjectPtr<USkeletalMeshComponent> Mesh;
		FVector At = FVector::ZeroVector; // camera frame, m
		FRotator Turn = FRotator::ZeroRotator;
		float Scale = 1.f;
	};
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> Meshes;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Props;
	TArray<FFigure> Figures;
	TWeakObjectPtr<AEFPTrain> Train;
	FVector CamAt = FVector(0.0, 60.0, -10.0); // train frame, m
	FRotator CamTurn = FRotator(10.0, -90.0, 0.0);
	float CamFov = 45.f;
	FTransform Camera() const;
};
