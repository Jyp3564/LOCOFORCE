#include "Core/EFPEditorTools.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"

bool UEFPEditorTools::SetSkeletonSocket(USkeleton* Skeleton, FName Socket, FName Bone, FVector Location, FRotator Rotation,
	bool bReplace, UStaticMesh* Preview)
{
	if (!Skeleton || Socket.IsNone() || Skeleton->GetReferenceSkeleton().FindBoneIndex(Bone) == INDEX_NONE) return false;
	USkeletalMeshSocket* S = nullptr;
	for (USkeletalMeshSocket* Each : Skeleton->Sockets)
		if (Each && Each->SocketName == Socket) S = Each;
	Skeleton->Modify();
	if (!S)
	{
		S = NewObject<USkeletalMeshSocket>(Skeleton, NAME_None, RF_Transactional);
		S->SocketName = Socket;
		Skeleton->Sockets.Add(S);
		bReplace = true;
	}
	if (bReplace)
	{
		S->BoneName = Bone;
		S->RelativeLocation = Location;
		S->RelativeRotation = Rotation;
		S->RelativeScale = FVector::OneVector;
	}
#if WITH_EDITORONLY_DATA
	if (Preview && Skeleton->PreviewAttachedAssetContainer.GetAttachedObjectByAttachName(Socket) != Preview)
		Skeleton->PreviewAttachedAssetContainer.AddUniqueAttachedObject(Preview, Socket);
#endif
	Skeleton->MarkPackageDirty();
	return true;
}
