// Pooled debris chunks on the Debris channel (they touch the ground only and deal no damage). At the cap the oldest
// chunk is recycled.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EFPDebrisPool.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UCLASS()
class FAPROJECT_API AEFPDebrisPool : public AActor
{
	GENERATED_BODY()

public:
	AEFPDebrisPool();

	/**
	 * Throws Count chunks from inside a block. SourceSizeUE is the block's full size in Unreal cm along its local
	 * axes; ChunkM the chunk edge in metres; BaseVelMS the starting velocity in m/s (Unreal axes).
	 */
	void Spawn(const FVector& CenterUE, const FQuat& Rotation, const FVector& SourceSizeUE, float ChunkM,
		const FLinearColor& Color, const FVector& BaseVelMS, int32 Count);
	void Clear();
	int32 NumLive() const { return Live.Num(); }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FChunk
	{
		TObjectPtr<UStaticMeshComponent> Mesh;
		TObjectPtr<UMaterialInstanceDynamic> MID;
		double DieAt = 0.0;
	};

	int32 Take();
	void Deactivate(int32 Index);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;

	TArray<FChunk> All;
	TArray<int32> Free;
	/** Live chunk indices, oldest first. */
	TArray<int32> Live;
};
