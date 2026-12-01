"""Undoes what the kick's leg particles needed on the playable characters (2026-11-27: the user kept the body aura
only): their EFP_* sampling regions out, Allow CPU Access back off. Saved/revert_kick_legs.log.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/revert_kick_legs.py" -unattended -nosplash -nullrhi
"""
import unreal

MESHES = ["/Game/EFP/Characters/Grandma/SK_Grandma", "/Game/EFP/Characters/RyuPerf/SK_RyuPerf",
          "/Game/KPOP_RYU/Mesh/SK_RYU_CASUAL_01"]
log = open(unreal.Paths.project_saved_dir() + "revert_kick_legs.log", "w")
for path in MESHES:
    skm = unreal.load_asset(path)
    info = skm.get_editor_property("sampling_info")
    regions = [r for r in info.get_editor_property("regions") if not str(r.get_editor_property("name")).startswith("EFP_")]
    info.set_editor_property("regions", regions)
    skm.set_editor_property("sampling_info", info)
    unreal.SkeletalMeshEditorSubsystem.set_allow_cpu_access(skm, False)
    unreal.EditorAssetLibrary.save_loaded_asset(skm)
    log.write("%s: regions %s, CPU access off\n" % (skm.get_name(), [str(r.get_editor_property("name")) for r in regions]))
log.close()
