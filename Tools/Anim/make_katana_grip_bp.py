"""BP_KatanaGripRig: the Blueprint of AEFPKatanaGripRig (the trooper, the katana on the skeleton's KatanaGrip socket, a pose
to see it in), placed in /Game/EFP/Maps/EFP_KatanaGrip by -run=EFPMakeKatanaGrip (run this first).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_katana_grip_bp.py" -unattended -nosplash -nullrhi
(forward slashes in the -script path: "\\r" in "Anim\\make..." is read as an escape)
"""
import unreal

FOLDER = "/Game/EFP/Dev"
NAME = "BP_KatanaGripRig"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
parent = unreal.load_class(None, "/Script/FAproject.EFPKatanaGripRig")
if eal.does_asset_exist(FOLDER + "/" + NAME):
    unreal.log("EFPGRIP %s exists, kept" % NAME)
else:
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    bp = tools.create_asset(NAME, FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    eal.save_asset(bp.get_path_name())
    unreal.log("EFPGRIP made %s (parent %s)" % (bp.get_path_name(), parent))
