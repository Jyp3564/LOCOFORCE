// What the Tools/ Python scripts can't do through the engine's own Python API, exposed to them
// (unreal.EFPEditorTools.<name>): a skeleton socket made by name (SkeletalMeshSocket's name is read-only to Python).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EFPEditorTools.generated.h"

class USkeleton;
class UStaticMesh;

UCLASS()
class FAPROJECT_API UEFPEditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Puts a socket on Skeleton (on Bone, at Location / Rotation from it); an existing one of that name is moved only
	 * if bReplace. Preview (if given) is pinned to it in the asset editors, as the katana on the trooper's KatanaGrip,
	 * so it can be set by hand there. Leaves the skeleton dirty (save it). False if the skeleton has no such bone.
	 */
	UFUNCTION(BlueprintCallable, Category = "EFP|Editor")
	static bool SetSkeletonSocket(USkeleton* Skeleton, FName Socket, FName Bone, FVector Location, FRotator Rotation,
		bool bReplace, UStaticMesh* Preview = nullptr);
};
