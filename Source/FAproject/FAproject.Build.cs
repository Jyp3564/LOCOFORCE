// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class FAproject : ModuleRules
{
	public FAproject(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Every file compiles on its own (2026-12-01). Many of them keep short file-scope names in an anonymous namespace
		// (M, Step, Orange, Sky, White...); in a unity file those collide (C2374) or hide another file's locals (C4459 as
		// an error) depending on which files happen to be merged, which changed when the file sizes and git state did.
		bUseUnity = false;

		// Sources live in Core/, Destruction/, Stage/, Tests/ and include each other as "Core/DamageMath.h".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore", "Niagara", "ProceduralMeshComponent" });

		// HUD text: Slate fonts (composite font from a font face, measuring for alignment).
		// UMG: the Esc settings menu (a widget blueprint from the SIMPLE GRAPHICS MENU pack).
		// RenderCore: the white texture the HUD's filled shapes (map, chips, arrows) are drawn with.
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "UMG", "RenderCore", "RHI", "Json" });

		// The villains' deaths and brace (2026-11-19): Epic's Physics Control plugin drives the ragdoll toward a pose
		// ("muscles"); AnimationCore's two-bone IK places the arms and legs of the brace.
		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsControl", "AnimationCore" });

		// LGUI (Fab, in the engine's Marketplace plugins, 2026-11-24): the weapon reticles and the gauge arc over the
		// trooper (Game/EFPHud3D). LTween comes in through its headers.
		PrivateDependencyModuleNames.AddRange(new string[] { "LGUI", "LTween" });

		// The dev film's sound (2026-11-27): the game's output recorded to a WAV (UAudioMixerBlueprintLibrary).
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioMixer" });
	}
}
