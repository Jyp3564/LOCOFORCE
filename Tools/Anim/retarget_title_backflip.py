"""The tumbling pass (AS_Manny_MultipleBackflip, from import_title_backflip.py) onto another title passenger
(2026-11-25: Grandma tumbles off the deck's back end and drops back in). Retargets through
RTG_PlatformerManny_to_<Id> (retarget_title_clips.py makes it) into /Game/EFP/Anims/<Id>/AS_Title_Backflips; then run
bake_title_root_motion.py char=<Id> to put its travel on the root.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_title_backflip.py char=Grandma" -unattended -nosplash -nullrhi
"""
import sys

import unreal

CHAR = next((a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("char=")), "Grandma")
MESHES = {"Grandma": "/Game/EFP/Characters/Grandma/SK_Grandma", "RyuPerf": "/Game/EFP/Characters/RyuPerf/SK_RyuPerf"}
SRC = "/Game/EFP/Anims/Source/AS_Manny_MultipleBackflip"
SRC_MESH = "/Game/3DPlatformerGameBundle/Demo/ThirdPersonAssets/Characters/Mannequins/Meshes/Manny_Simple_SK"
OUT = "/Game/EFP/Anims/" + CHAR
NAME = "AS_Title_Backflips"
LOG = unreal.Paths.project_saved_dir() + "retarget_title_backflip.log"

eal = unreal.EditorAssetLibrary
rtg = unreal.load_asset("/Game/EFP/Anims/Rigs/RTG_PlatformerManny_to_" + CHAR)
data = unreal.AssetRegistryHelpers.get_asset_registry().get_asset_by_object_path(SRC + ".AS_Manny_MultipleBackflip")
if eal.does_asset_exist(OUT + "/" + NAME):
    eal.delete_asset(OUT + "/" + NAME)
res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([data], unreal.load_asset(SRC_MESH), unreal.load_asset(MESHES[CHAR]), rtg,
                                                             "", "", "", "", OUT, False, False, True)
anim = None
for ad in res:
    obj = ad.get_asset()
    if isinstance(obj, unreal.AnimSequence):
        anim = obj
    else:
        eal.save_asset(obj.get_path_name())
if anim.get_path_name().split(".")[0] != OUT + "/" + NAME:
    eal.rename_asset(anim.get_path_name(), OUT + "/" + NAME)
    anim = unreal.load_asset(OUT + "/" + NAME)
anim.set_editor_property("enable_root_motion", False)
unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
eal.save_asset(anim.get_path_name())
with open(LOG, "w") as f:
    f.write("%s: %.3f s\n" % (anim.get_path_name(), unreal.AnimationLibrary.get_sequence_length(anim)))
