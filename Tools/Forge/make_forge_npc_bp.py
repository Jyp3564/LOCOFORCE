"""BP_ForgeNpcRig: the Blueprint of AEFPForgeNpcRig (the 강화 NPC, her hammer on the skeleton's ForgeHammer socket, the
strikes to see it in). The game reads the Hammer component's mesh and its place on the socket from this Blueprint.
Run this first, then -run=EFPMakeForgeNpc (the socket and the level /Game/EFP/Maps/EFP_ForgeNpc).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/make_forge_npc_bp.py" -unattended -nosplash -nullrhi
(forward slashes in the -script path)
An existing Blueprint is kept: it holds what the user set.
"""
import unreal

FOLDER = "/Game/EFP/Dev"
NAME = "BP_ForgeNpcRig"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
parent = unreal.load_class(None, "/Script/FAproject.EFPForgeNpcRig")
if eal.does_asset_exist(FOLDER + "/" + NAME):
    unreal.log("EFPFORGE %s exists, kept" % NAME)
else:
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    bp = tools.create_asset(NAME, FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    eal.save_asset(bp.get_path_name())
    unreal.log("EFPFORGE made %s (parent %s)" % (bp.get_path_name(), parent))
