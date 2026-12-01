#include "Game/EFPMakeForgeNpcCommandlet.h"
#include "Game/EFPForgeNpcRig.h"
#include "Core/EFPAssets.h"
#include "Core/EFPTuning.h"
#include "Animation/Skeleton.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogEFPForgeNpc, Log, All);

UEFPMakeForgeNpcCommandlet::UEFPMakeForgeNpcCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

namespace
{
	bool SaveForgeNpc(UPackage* Pkg, UObject* Asset, const FString& Extension)
	{
		Pkg->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), Extension);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		const bool bSaved = UPackage::SavePackage(Pkg, Asset, *File, Args);
		UE_LOG(LogEFPForgeNpc, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** The hammer's socket on her skeleton (and the hammer pinned to it in the asset editors). */
	bool MakeHammerSocket(bool bReset)
	{
		const FEFPTuning& T = FEFPTuning::Get();
		USkeletalMesh* Mesh = T.ForgeNpcMesh.IsEmpty() ? nullptr : LoadObject<USkeletalMesh>(nullptr, *T.ForgeNpcMesh);
		USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
		UStaticMesh* HammerMesh = nullptr;
		FTransform OnSocket;
		AEFPForgeNpcRig::HammerOnSocket(HammerMesh, OnSocket);
		if (!Skeleton || !HammerMesh)
		{
			UE_LOG(LogEFPForgeNpc, Error, TEXT("No NPC skeleton (%s) or hammer mesh"), *T.ForgeNpcMesh);
			return false;
		}
		const FName Hand(*(TEXT("hand_") + T.ForgeHammerArm));
		if (Mesh->GetRefSkeleton().FindBoneIndex(Hand) == INDEX_NONE)
		{
			UE_LOG(LogEFPForgeNpc, Error, TEXT("The NPC has no %s"), *Hand.ToString());
			return false;
		}
		const FName Name = AEFPForgeNpcRig::SocketName();
		USkeletalMeshSocket* Socket = nullptr;
		for (USkeletalMeshSocket* S : Skeleton->Sockets)
			if (S && S->SocketName == Name) Socket = S;
		bool bChanged = false;
		if (!Socket || bReset)
		{
			const FTransform InHand = AEFPForgeNpcRig::DefaultSocket(HammerMesh);
			if (!Socket)
			{
				Socket = NewObject<USkeletalMeshSocket>(Skeleton, NAME_None, RF_Transactional);
				Socket->SocketName = Name;
				Skeleton->Sockets.Add(Socket);
			}
			Socket->BoneName = Hand;
			Socket->RelativeLocation = InHand.GetLocation();
			Socket->RelativeRotation = InHand.Rotator();
			Socket->RelativeScale = InHand.GetScale3D();
			bChanged = true;
			UE_LOG(LogEFPForgeNpc, Display, TEXT("Socket %s on %s: %s %s scale %s"), *Name.ToString(), *Hand.ToString(), *Socket->RelativeLocation.ToString(),
				*Socket->RelativeRotation.ToString(), *Socket->RelativeScale.ToString());
		}
		else UE_LOG(LogEFPForgeNpc, Display, TEXT("Socket %s kept (as set by hand) on %s: %s %s scale %s"), *Name.ToString(), *Socket->BoneName.ToString(),
			*Socket->RelativeLocation.ToString(), *Socket->RelativeRotation.ToString(), *Socket->RelativeScale.ToString());
#if WITH_EDITORONLY_DATA
		if (Skeleton->PreviewAttachedAssetContainer.GetAttachedObjectByAttachName(Name) != HammerMesh)
		{
			Skeleton->PreviewAttachedAssetContainer.AddUniqueAttachedObject(HammerMesh, Name);
			bChanged = true;
		}
#endif
		return !bChanged || SaveForgeNpc(Skeleton->GetOutermost(), Skeleton, FPackageName::GetAssetPackageExtension());
	}

	/** The level: a floor, light, a block as tall as the anvil's top and the rig behind it, hammering. */
	bool MakeForgeNpcMap(bool bReset)
	{
		const FString File = FPackageName::LongPackageNameToFilename(UEFPMakeForgeNpcCommandlet::MapPackage, FPackageName::GetMapPackageExtension());
		if (FPaths::FileExists(File) && !bReset)
		{
			UE_LOG(LogEFPForgeNpc, Display, TEXT("%s kept (-ResetMap to make it again)"), *File);
			return true;
		}
		UClass* Rig = LoadClass<AEFPForgeNpcRig>(nullptr, AEFPForgeNpcRig::RigClass);
		if (!Rig)
		{
			UE_LOG(LogEFPForgeNpc, Warning, TEXT("No %s (Tools/Forge/make_forge_npc_bp.py): placing the C++ rig"), AEFPForgeNpcRig::RigClass);
			Rig = AEFPForgeNpcRig::StaticClass();
		}
		UPackage* Pkg = CreatePackage(UEFPMakeForgeNpcCommandlet::MapPackage);
		Pkg->FullyLoad();
		UWorld* World = UWorld::CreateWorld(EWorldType::Inactive, false, FName(TEXT("EFP_ForgeNpc")), Pkg);
		if (!World) return false;
		World->SetFlags(RF_Public | RF_Standalone);
		FActorSpawnParameters P;
		P.ObjectFlags = RF_Transactional;

		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-40.f, -120.f, 0.f), P);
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
		Floor->SetActorScale3D(FVector(8.0, 8.0, 0.1));

		// She stands at the origin facing +Y (her mesh's front); the block in front of her is as tall as the anvil's
		// top in the game (136 cm), and the rig's PreviewTarget lands the hammer's head on it.
		AActor* A = World->SpawnActor<AActor>(Rig, FTransform::Identity, P);
		FVector Target(0.0, 55.0, 141.0);
		if (AEFPForgeNpcRig* R = Cast<AEFPForgeNpcRig>(A))
		{
			R->bPlay = true;
			Target = R->PreviewTarget;
		}
#if WITH_EDITOR
		if (A) A->SetActorLabel(TEXT("ForgeNpc"));
#endif
		const double Top = Target.Z - FEFPTuning::Get().ForgeStrikeHeadUp;
		AStaticMeshActor* Block = World->SpawnActor<AStaticMeshActor>(FVector(Target.X, Target.Y, Top * 0.5), FRotator::ZeroRotator, P);
		Block->GetStaticMeshComponent()->SetStaticMesh(EFPAssets::Cube());
		Block->SetActorScale3D(FVector(0.9, 0.4, Top / 100.0));
#if WITH_EDITOR
		Block->SetActorLabel(TEXT("AnvilHeight"));
#endif
		World->SpawnActor<APlayerStart>(FVector(-150, 260, 150), FRotator(0, -60, 0), P);
		World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
#if WITH_EDITORONLY_DATA
		// The editor's view: from in front of her, on the hammer's side, at the height of her hands.
		World->EditorViews.SetNum(4);
		for (FLevelViewportInfo& V : World->EditorViews)
			V = FLevelViewportInfo(FVector(-150, 260, 160), FRotator(-5.0, -58.0, 0.0), DEFAULT_ORTHOZOOM);
#endif
		FAssetRegistryModule::AssetCreated(World);
		const bool bSaved = SaveForgeNpc(Pkg, World, FPackageName::GetMapPackageExtension());
		World->DestroyWorld(false);
		return bSaved;
	}
}

int32 UEFPMakeForgeNpcCommandlet::Main(const FString& Params)
{
	const bool bSocket = MakeHammerSocket(FParse::Param(*Params, TEXT("ResetSocket")));
	const bool bMap = MakeForgeNpcMap(FParse::Param(*Params, TEXT("ResetMap")));
	return bSocket && bMap ? 0 : 1;
}
