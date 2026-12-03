#include "Core/EFPAssets.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/StaticMeshComponent.h"
#include "Core/EFPTypes.h"
#include "Misc/Paths.h"
#include "Player/EFPKatanaGripRig.h"

namespace
{
	template <typename T>
	T* LoadCached(TWeakObjectPtr<T>& Cache, const TCHAR* Path)
	{
		if (!Cache.IsValid()) Cache = LoadObject<T>(nullptr, Path);
		return Cache.Get();
	}
}

namespace EFPAssets
{
	UStaticMesh* Cube()
	{
		static TWeakObjectPtr<UStaticMesh> C;
		return LoadCached(C, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}

	UStaticMesh* Cylinder()
	{
		static TWeakObjectPtr<UStaticMesh> C;
		return LoadCached(C, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}

	UStaticMesh* Sphere()
	{
		static TWeakObjectPtr<UStaticMesh> C;
		return LoadCached(C, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}

	UMaterialInterface* BaseMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> C;
		return LoadCached(C, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	USkeletalMesh* TrooperMesh()
	{
		return CharacterMesh(0);
	}

	namespace
	{
		// KickPoseFoot: foot_r in each one's retargeted AS_Trooper_KickHold (Saved/retarget_characters.log "kick" lines).
		// The trooper (the Tester), Lily, Hat and Bun were deleted on the user's word (2026-11-24), assets and all.
		const FCharacterDef GCharacters[] = {
			{ TEXT("Grandma"), TEXT("Grandma"), TEXT("/Game/EFP/Characters/Grandma/SK_Grandma.SK_Grandma"), TEXT("Grandma"), FVector(-12.0, 33.0, 26.0), true, true },
			{ TEXT("Ryu"), TEXT("Ryu"), TEXT("/Game/KPOP_RYU/Mesh/SK_RYU_CASUAL_01.SK_RYU_CASUAL_01"), TEXT("Ryu"), FVector(-17.0, 35.0, 31.0), false },
			// Ryu in her performance outfit with Lily's head and a bun (the user's RYU_PERF_ourface.blend)
			{ TEXT("RyuPerf"), TEXT("Lina"), TEXT("/Game/EFP/Characters/RyuPerf/SK_RyuPerf.SK_RyuPerf"), TEXT("RyuPerf"), FVector(-13.0, 45.0, 31.0) },
		};
	}

	int32 NumCharacters()
	{
		return UE_ARRAY_COUNT(GCharacters);
	}

	const FCharacterDef& Character(int32 Index)
	{
		return GCharacters[FMath::Clamp(Index, 0, NumCharacters() - 1)];
	}

	int32 FindCharacter(const FString& Id)
	{
		for (int32 I = 0; I < NumCharacters(); I++)
			if (Id.Equals(GCharacters[I].Id, ESearchCase::IgnoreCase)) return I;
		return INDEX_NONE;
	}

	int32 NumSelectable()
	{
		int32 N = 0;
		for (const FCharacterDef& C : GCharacters) N += C.bSelectable ? 1 : 0;
		return N;
	}

	int32 SelectableCharacter(int32 Slot)
	{
		int32 First = INDEX_NONE;
		for (int32 I = 0; I < NumCharacters(); I++)
		{
			if (!GCharacters[I].bSelectable) continue;
			if (First == INDEX_NONE) First = I;
			if (Slot-- == 0) return I;
		}
		return FMath::Max(0, First);
	}

	int32 SelectSlotOf(int32 Index)
	{
		if (Index < 0 || Index >= NumCharacters() || !GCharacters[Index].bSelectable) return INDEX_NONE;
		int32 Slot = 0;
		for (int32 I = 0; I < Index; I++) Slot += GCharacters[I].bSelectable ? 1 : 0;
		return Slot;
	}

	USkeletalMesh* CharacterMesh(int32 Index)
	{
		static TWeakObjectPtr<USkeletalMesh> Cache[UE_ARRAY_COUNT(GCharacters)];
		const int32 I = FMath::Clamp(Index, 0, NumCharacters() - 1);
		return LoadCached(Cache[I], GCharacters[I].Mesh);
	}

	UAnimSequence* CharacterAnim(int32 Index, const TCHAR* Name)
	{
		const FCharacterDef& C = Character(Index);
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/EFP/Anims/%s/%s.%s"), C.Anims, Name, Name));
	}

	UStaticMesh* KatanaMesh()
	{
		static TWeakObjectPtr<UStaticMesh> C;
		return LoadCached(C, TEXT("/Game/EFP/Weapons/Katana/SM_Katana.SM_Katana"));
	}

	FName KatanaGripSocket()
	{
		static const FName Name(TEXT("KatanaGrip"));
		return Name;
	}

	FTransform KatanaInSocket()
	{
		// (read each time it is asked for: a handful of times a run, and the blueprint may have been saved since)
		static TWeakObjectPtr<UClass> Rig;
		if (!Rig.IsValid()) Rig = LoadClass<AEFPKatanaGripRig>(nullptr, TEXT("/Game/EFP/Dev/BP_KatanaGripRig.BP_KatanaGripRig_C"));
		const AEFPKatanaGripRig* Default = Rig.IsValid() ? Cast<AEFPKatanaGripRig>(Rig->GetDefaultObject()) : nullptr;
		if (!Default || !Default->Katana) return FTransform::Identity;
		return FTransform(Default->Katana->GetRelativeRotation(), Default->Katana->GetRelativeLocation());
	}

	bool KatanaGripFromHand(const USkeletalMesh* Mesh, float AlongPalm, FTransform& Out)
	{
		if (!Mesh) return false;
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		auto RefCS = [&Ref](const TCHAR* Bone, FTransform& Tf)
		{
			int32 I = Ref.FindBoneIndex(Bone);
			if (I == INDEX_NONE) return false;
			Tf = FTransform::Identity;
			for (; I != INDEX_NONE; I = Ref.GetParentIndex(I)) Tf = Tf * Ref.GetRefBonePose()[I];
			return true;
		};
		FTransform HandTf, IndexTf, PinkyTf, MiddleTf;
		if (!RefCS(TEXT("hand_r"), HandTf) || !RefCS(TEXT("index_01_r"), IndexTf) || !RefCS(TEXT("pinky_01_r"), PinkyTf)
			|| !RefCS(TEXT("middle_01_r"), MiddleTf)) return false;
		const FVector Hand = HandTf.GetLocation(), Index = IndexTf.GetLocation(), Pinky = PinkyTf.GetLocation();
		const FVector Along = (Index - Pinky).GetSafeNormal();
		if (Along.IsNearlyZero()) return false;
		const FVector Fist = FMath::Lerp(Hand, (Index + Pinky) * 0.5, (double)AlongPalm);
		const FQuat Rot = FRotationMatrix::MakeFromXZ(Along, MiddleTf.GetLocation() - Hand).ToQuat();
		Out = FTransform(Rot, Fist).GetRelativeTransform(HandTf);
		return true;
	}

	UAnimSequence* TrooperAnim(const TCHAR* Name)
	{
		return CharacterAnim(0, Name);
	}

	namespace
	{
		struct FVillain { const TCHAR* Folder; const TCHAR* Mesh; const TCHAR* Anims; };
		const FVillain GVillains[4] = {
			{ TEXT("SciFITrooper-01"), TEXT("SK_SciFITrooper-01"), TEXT("Trooper01") },
			{ TEXT("SciFITrooper-02"), TEXT("SK_SciFiTrooperV2"), TEXT("Trooper02") },
			{ TEXT("SciFITrooper_Girl_01"), TEXT("SK_SciFiTrooperGirlV1"), TEXT("Girl01") },
			{ TEXT("SciFITrooper_Girl_02"), TEXT("SK_SciFiTrooperGirlV2"), TEXT("Girl02") },
		};
	}

	USkeletalMesh* VillainMesh(int32 Index)
	{
		const FVillain& V = GVillains[FMath::Clamp(Index, 0, 3)];
		return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Assets/Characters/Sci-FI_Troopers_Collection/%s/SkeletalMesh/%s.%s"),
			V.Folder, V.Mesh, V.Mesh));
	}

	UAnimSequence* VillainAnim(int32 Index, const TCHAR* Clip)
	{
		const FVillain& V = GVillains[FMath::Clamp(Index, 0, 3)];
		const FString Name = FCString::Strcmp(Clip, TEXT("Down")) == 0
			? FString::Printf(TEXT("Knock_Down_Start_Seq_%s"), V.Anims)
			: FString::Printf(TEXT("M_Neutral_Stand_Idle_Loop_%s"), V.Anims);
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Assets/Animation/TrooperAnims/%s/%s.%s"), V.Anims, *Name, *Name));
	}

	float StandingHeightCm(const USkeletalMesh* Mesh)
	{
		if (!Mesh) return 182.f;
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const TArray<FTransform>& Pose = Ref.GetRefBonePose();
		TArray<FTransform> CS;
		CS.SetNum(Pose.Num());
		double Top = 0.0;
		for (int32 I = 0; I < Pose.Num(); I++)
		{
			const int32 Parent = Ref.GetParentIndex(I);
			CS[I] = Parent >= 0 ? Pose[I] * CS[Parent] : Pose[I];
			Top = FMath::Max(Top, CS[I].GetLocation().Z);
		}
		return Top > 50.0 ? (float)(Top * 1.07) : 182.f;
	}

	FVillainLook IslandVillain(ETargetKind Kind, int32 Variant)
	{
		static const TCHAR* const Grunts[] = {
			TEXT("Corpse/Corpse_Sword"), TEXT("Corpse_Basic/Corpse_Basic"), TEXT("Corpse_Spear/CorpseSpear_Mesh"),
			TEXT("Corpse_Melee/Corpse_Melee"), TEXT("Grenadier/Grenadier_Mesh"),
		};
		static const TCHAR* const Exposed[] = { TEXT("Archer/Archer"), TEXT("Wizard/Wizard_Mesh") };
		static const TCHAR* const Bigs[] = { TEXT("Large_Sword/Large_Sword"), TEXT("Large/Large_Mesh") };
		const int32 V = FMath::Abs(Variant);
		const TCHAR* Rel = Grunts[V % UE_ARRAY_COUNT(Grunts)];
		switch (Kind)
		{
		case ETargetKind::Armored: Rel = TEXT("Sploder/Sploder_Mesh"); break;
		case ETargetKind::Exposed: Rel = Exposed[V % UE_ARRAY_COUNT(Exposed)]; break;
		case ETargetKind::Big: Rel = Bigs[V % UE_ARRAY_COUNT(Bigs)]; break;
		default: break;
		}
		FVillainLook L;
		const FString Leaf = FPaths::GetCleanFilename(Rel);
		L.Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/CityofBrass_Enemies/Meshes/Enemy/%s.%s"), Rel, *Leaf));
		L.Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/CityofBrass_Enemies/Meshes/Enemy/Corpse/animation/Corpse_passive_idle.Corpse_passive_idle"));
		L.HeightCm = StandingHeightCm(L.Mesh);
		L.YawDeg = 180.f; // they face their +X
		return L;
	}

	UMaterialInstanceDynamic* Tint(UStaticMeshComponent* C, const FLinearColor& Color)
	{
		if (!C || !BaseMaterial()) return nullptr;
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMaterial(), C);
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		C->SetMaterial(0, MID);
		return MID;
	}
}
