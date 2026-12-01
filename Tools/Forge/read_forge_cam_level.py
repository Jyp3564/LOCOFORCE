"""Reads back what the user placed in /Game/EFP/Maps/EFP_ForgeCam (the forge actors and the camera, rail frame) into
Saved/ForgeCamLevel.json, to set the game's Forge* numbers from.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/read_forge_cam_level.py" -unattended -nosplash -nullrhi
"""
import json
import unreal

unreal.EditorLoadingAndSavingUtils.load_map("/Game/EFP/Maps/EFP_ForgeCam")
out = {}
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    label = a.get_actor_label()
    if str(a.get_folder_path()) not in ("Forge",) and label not in ("ForgeCamera",):
        continue
    t = a.get_actor_transform()
    r = t.rotation.rotator()
    e = {"loc": [t.translation.x, t.translation.y, t.translation.z], "rot": [r.pitch, r.yaw, r.roll],
         "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}
    if isinstance(a, unreal.StaticMeshActor):
        m = a.static_mesh_component.static_mesh
        if m:
            b = m.get_bounding_box()
            e["mesh"] = m.get_path_name()
            e["bounds"] = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
    out[label] = e
json.dump(out, open(unreal.Paths.project_saved_dir() + "ForgeCamLevel.json", "w"), indent=1)
