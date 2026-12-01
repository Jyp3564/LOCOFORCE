#include "Game/EFPMakeKatanaGripCommandlet.h"
#include "Player/EFPKatanaGripRig.h"
#include "Core/EFPAssets.h"
#include "Core/EFPTuning.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequence.h"
#include "Animation/PreviewAssetAttachComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogEFPKatanaGrip, Log, All);

UEFPMakeKatanaGripCommandlet::UEFPMakeKatanaGripCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

namespace
{
	bool Save(UPackage* Pkg, UObject* Asset, const FString& Extension)
	{
		Pkg->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), Extension);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		const bool bSaved = UPackage::SavePackage(Pkg, Asset, *File, Args);
		UE_LOG(LogEFPKatanaGrip, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** The grip socket on the skeleton (and the katana pinned to it in the asset editors). */
	bool MakeSocket(bool bReset)
	{
		USkeletalMesh* Mesh = EFPAssets::TrooperMesh();
		USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
		UStaticMesh* Katana = EFPAssets::KatanaMesh();
		if (!Skeleton || !Katana)
		{
			UE_LOG(LogEFPKatanaGrip, Error, TEXT("No trooper skeleton or katana mesh"));
			return false;
		}
		const FName Name = EFPAssets::KatanaGripSocket();
		USkeletalMeshSocket* Socket = nullptr;
		for (USkeletalMeshSocket* S : Skeleton->Sockets)
			if (S && S->SocketName == Name) Socket = S;
		bool bChanged = false;
		if (!Socket || bReset)
		{
			FTransform InHand;
			if (!EFPAssets::KatanaGripFromHand(Mesh, FEFPTuning::Get().KatanaGripAlongPalm, InHand))
			{
				UE_LOG(LogEFPKatanaGrip, Error, TEXT("The trooper has no hand_r / index_01_r / pinky_01_r / middle_01_r"));
				return false;
			}
			if (!Socket)
			{
				Socket = NewObject<USkeletalMeshSocket>(Skeleton, NAME_None, RF_Transactional);
				Socket->SocketName = Name;
				Skeleton->Sockets.Add(Socket);
			}
			Socket->BoneName = TEXT("hand_r");
			Socket->RelativeLocation = InHand.GetLocation();
			Socket->RelativeRotation = InHand.Rotator();
			Socket->RelativeScale = FVector::OneVector;
			bChanged = true;
			UE_LOG(LogEFPKatanaGrip, Display, TEXT("Socket %s on hand_r: %s %s"), *Name.ToString(), *Socket->RelativeLocation.ToString(),
				*Socket->RelativeRotation.ToString());
		}
		else UE_LOG(LogEFPKatanaGrip, Display, TEXT("Socket %s kept (as set by hand): %s %s"), *Name.ToString(),
			*Socket->RelativeLocation.ToString(), *Socket->RelativeRotation.ToString());
#if WITH_EDITORONLY_DATA
		if (Skeleton->PreviewAttachedAssetContainer.GetAttachedObjectByAttachName(Name) != Katana)
		{
			Skeleton->PreviewAttachedAssetContainer.AddUniqueAttachedObject(Katana, Name);
			bChanged = true;
		}
#endif
		return !bChanged || Save(Skeleton->GetOutermost(), Skeleton, FPackageName::GetAssetPackageExtension());
	}

	/** The grip level: a floor, light, and three rigs - the stance, the glide and the strike. */
	bool MakeMap(bool bReset)
	{
		const FString File = FPackageName::LongPackageNameToFilename(UEFPMakeKatanaGripCommandlet::MapPackage, FPackageName::GetMapPackageExtension());
		if (FPaths::FileExists(File) && !bReset)
		{
			UE_LOG(LogEFPKatanaGrip, Display, TEXT("%s kept (-ResetMap to make it again)"), *File);
			return true;
		}
		UClass* Rig = LoadClass<AEFPKatanaGripRig>(nullptr, UEFPMakeKatanaGripCommandlet::RigClass);
		if (!Rig)
		{
			UE_LOG(LogEFPKatanaGrip, Warning, TEXT("No %s (Tools/Anim/make_katana_grip_bp.py): placing the C++ rig"), UEFPMakeKatanaGripCommandlet::RigClass);
			Rig = AEFPKatanaGripRig::StaticClass();
		}
		UPackage* Pkg = CreatePackage(UEFPMakeKatanaGripCommandlet::MapPackage);
		Pkg->FullyLoad();
		UWorld* World = UWorld::CreateWorld(EWorldType::Inactive, false, FName(TEXT("EFP_KatanaGrip")), Pkg);
		if (!World) return false;
		World->SetFlags(RF_Public | RF_Standalone);
		FActorSpawnParameters P;
		P.ObjectFlags = RF_Transactional;

		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-40.f, -150.f, 0.f), P);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			L->SetMobility(EComponentMobility::Movable);
			L->SetIntensity(8.f);
			L->SetAtmosphereSunLight(true);
		}
		AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		USkyAtmosphereComponent* Atmo = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"), RF_Transactional);
		Sky->SetRootComponent(Atmo);
		Sky->AddInstanceComponent(Atmo);
		Atmo->RegisterComponent();
		ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(FVector(0, 0, 500), FRotator::ZeroRotator, P);
		if (USkyLightComponent* S = SkyLight->GetLightComponent())
		{
			S->SetMobility(EComponentMobility::Movable);
			S->bRealTimeCapture = true;
		}
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -5), FRotator::ZeroRotator, P);
		Floor->GetStaticMeshComponent()->SetStaticMesh(EFPAssets::Cube());
		Floor->SetActorScale3D(FVector(12.0, 12.0, 0.1));

		// Three in a row facing +X (the camera's side), 1.6 m apart: the stance, the glide, the swing mid-strike.
		struct FPose { const TCHAR* Label; const TCHAR* Clip; float Time; double Y; double Z; };
		const FPose Poses[] = {
			{ TEXT("Grip_Stance"), TEXT("AS_Trooper_IdleKatana"), 0.f, -160.0, 0.0 },
			{ TEXT("Grip_Glide"), TEXT("Dive_Forward_A_Anim"), 0.f, 0.0, 60.0 },
			{ TEXT("Grip_Strike"), TEXT("AS_Trooper_AirStrikeEnd"), 0.14f, 160.0, 0.0 },
		};
		for (const FPose& Pose : Poses)
		{
			AActor* A = World->SpawnActor<AActor>(Rig, FTransform(FRotator(0.0, -90.0, 0.0), FVector(0.0, Pose.Y, Pose.Z)), P);
			if (AEFPKatanaGripRig* R = Cast<AEFPKatanaGripRig>(A))
			{
				R->PreviewAnim = EFPAssets::TrooperAnim(Pose.Clip);
				R->PreviewTime = Pose.Time;
			}
#if WITH_EDITOR
			if (A) A->SetActorLabel(Pose.Label);
#endif
		}
		World->SpawnActor<APlayerStart>(FVector(320, 0, 100), FRotator(0, 180, 0), P);
		World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
#if WITH_EDITORONLY_DATA
		// The editor's view, front right of the row, a little above the hands.
		World->EditorViews.SetNum(4);
		for (FLevelViewportInfo& V : World->EditorViews)
			V = FLevelViewportInfo(FVector(330, 120, 150), FRotator(-8.0, -165.0, 0.0), DEFAULT_ORTHOZOOM);
#endif
		FAssetRegistryModule::AssetCreated(World);
		const bool bSaved = Save(Pkg, World, FPackageName::GetMapPackageExtension());
		World->DestroyWorld(false);
		return bSaved;
	}
}

int32 UEFPMakeKatanaGripCommandlet::Main(const FString& Params)
{
	const bool bSocket = MakeSocket(FParse::Param(*Params, TEXT("ResetGrip")));
	const bool bMap = MakeMap(FParse::Param(*Params, TEXT("ResetMap")));
	return bSocket && bMap ? 0 : 1;
}
