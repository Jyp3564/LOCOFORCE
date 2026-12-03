// Engine placeholder meshes and flat-colour materials, until the art for blocks and soldiers is in.

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class USkeletalMesh;
class UAnimSequence;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
enum class ETargetKind : uint8;

namespace EFPAssets
{
	/** 100 cm cube, pivot at the centre. */
	FAPROJECT_API UStaticMesh* Cube();
	/** 100 cm diameter, 100 cm tall, pivot at the centre. */
	FAPROJECT_API UStaticMesh* Cylinder();
	/** 100 cm diameter. */
	FAPROJECT_API UStaticMesh* Sphere();
	FAPROJECT_API UMaterialInterface* BaseMaterial();
	/** The player's body before a character is put on: character 0. */
	FAPROJECT_API USkeletalMesh* TrooperMesh();

	/**
	 * A playable character (the character select before the game, 2026-11-24): Grandma (the user's .blend,
	 * Tools/Characters), Ryu (Fab's KPOP RYU, casual 01) and RyuPerf (Ryu's performance outfit with the user's own head
	 * and a bun, their .blend). All play alike: every clip the game plays was retargeted onto each from the trooper's
	 * (Tools/Anim/retarget_trooper_to_characters.py) into /Game/EFP/Anims/<Anims>, and each skeleton has its own
	 * KatanaGrip socket. The trooper itself (the Tester, the clips' source) and Lily, Hat and Bun were deleted
	 * (the user, 2026-11-24): a new character can't be retargeted from the Tester any more.
	 */
	struct FCharacterDef
	{
		const TCHAR* Id;   // saved, and -EFPCharacter=<Id>
		const TCHAR* Name; // on the select screen (English, the user 2026-12-03: RyuPerf shows as Lina)
		const TCHAR* Mesh; // the skeletal mesh's object path
		const TCHAR* Anims; // the clips' folder under /Game/EFP/Anims
		/** Where the kicking foot is in the held kick pose (mesh space, cm); zero: EFPTuning KickPoseFoot (the
		 *  trooper's, tuned). */
		FVector KickPoseFoot;
		/** Offered on the character select (Ryu is not, the user 2026-11-29; she still plays with -EFPCharacter=Ryu). */
		bool bSelectable = true;
		/** Her weapon, the only one she has (the user, 2026-12-03: 무대 류 the kick, 할머니 the katana): the katana, else the kick. */
		bool bKatana = false;
	};
	FAPROJECT_API int32 NumCharacters();
	/** Clamped to the table. */
	FAPROJECT_API const FCharacterDef& Character(int32 Index);
	/** By Id (any case); INDEX_NONE if none. */
	FAPROJECT_API int32 FindCharacter(const FString& Id);
	/** The ones the character select offers, in its order: how many, the table index of the Slot-th, and a character's
	 *  slot (INDEX_NONE: not offered). */
	FAPROJECT_API int32 NumSelectable();
	FAPROJECT_API int32 SelectableCharacter(int32 Slot);
	FAPROJECT_API int32 SelectSlotOf(int32 Index);
	FAPROJECT_API USkeletalMesh* CharacterMesh(int32 Index);
	/** One of the trooper's clips (by its name in /Game/EFP/Anims/Trooper) as retargeted onto this character. */
	FAPROJECT_API UAnimSequence* CharacterAnim(int32 Index, const TCHAR* Name);
	/** The katana (the user's tetsunami-katana, Tools/Weapons/import_katana.py): origin in the grip 6 cm behind the
	 *  guard, +X toward the tip (108 cm out, the pommel 32 cm back), +Z toward the cutting edge. */
	FAPROJECT_API UStaticMesh* KatanaMesh();
	/** A clip on character 0's skeleton by name (the grip rig's poses). */
	FAPROJECT_API UAnimSequence* TrooperAnim(const TCHAR* Name);
	/**
	 * Where the sword sits in the right hand: the socket on the trooper's skeleton the sword hangs from (hand_r's child,
	 * set by hand in the skeleton editor - the katana is pinned to it there as a preview, 2026-11-24, -run=EFPMakeKatanaGrip).
	 */
	FAPROJECT_API FName KatanaGripSocket();
	/**
	 * Where the sword sits on that socket: the Katana component's place in BP_KatanaGripRig (/Game/EFP/Dev), which the
	 * user sets by hand there (2026-11-27: 2 cm along the socket's Y) - the game, the character select and the grip
	 * level all hold it the same. Identity without the blueprint.
	 */
	FAPROJECT_API FTransform KatanaInSocket();
	/**
	 * The grip worked out from the reference pose (what the socket starts as, and the fallback without it): across the
	 * knuckles (pinky_01 to index_01), AlongPalm of the way from the hand bone to them, the edge toward the fingers.
	 * Out is relative to hand_r.
	 */
	FAPROJECT_API bool KatanaGripFromHand(const USkeletalMesh* Mesh, float AlongPalm, FTransform& Out);
	/**
	 * The villains (the Sci-Fi Troopers, from NobleThief): Index 0 Trooper01, 1 Trooper02, 2 Girl01, 3 Girl02.
	 * Clip: "Idle" (standing, looped) or "Down" (knocked down).
	 */
	FAPROJECT_API USkeletalMesh* VillainMesh(int32 Index);
	FAPROJECT_API UAnimSequence* VillainAnim(int32 Index, const TCHAR* Clip);

	/** A villain's body, its idle, how tall it stands (cm) and the turn that faces it down its own +Y. */
	struct FVillainLook
	{
		USkeletalMesh* Mesh = nullptr;
		UAnimSequence* Idle = nullptr;
		float HeightCm = 182.f;
		float YawDeg = 90.f;
	};
	/**
	 * The desert island's crew (region 1, 2026-11-18): City of Brass's cursed dead (/Game/CityofBrass_Enemies).
	 * Grunts are the skeletons, Variant picking one of five; armoured the dark armoured one; exposed the archer or
	 * the sorceress; big a green ghoul. All on one skeleton, all idling on its passive idle.
	 */
	FAPROJECT_API FVillainLook IslandVillain(ETargetKind Kind, int32 Variant);
	/** Standing height (cm) from the reference pose: the highest bone plus the crown above it. */
	FAPROJECT_API float StandingHeightCm(const USkeletalMesh* Mesh);
	/** Tints the component's material (BasicShapeMaterial's "Color" parameter). */
	FAPROJECT_API UMaterialInstanceDynamic* Tint(UStaticMeshComponent* C, const FLinearColor& Color);
}
