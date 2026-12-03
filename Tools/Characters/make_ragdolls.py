"""Ragdoll bodies for the playable characters (2026-12-03, the user: a glide that runs into something without attacking
goes limp). Grandma's and RyuPerf's meshes came from the user's .blend files with no physics asset: this makes one for
each from its bones (the engine's default capsules, as the physics asset editor's "create" does) and sets it on the mesh.
An existing one is kept unless "reset" is passed.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Characters/make_ragdolls.py" -unattended -nosplash -nullrhi
"""
import sys
import unreal

MESHES = [
    "/Game/EFP/Characters/Grandma/SK_Grandma",
    "/Game/EFP/Characters/RyuPerf/SK_RyuPerf",
]
reset = "reset" in sys.argv[1:]
lines = []
sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
for path in MESHES:
    mesh = unreal.load_asset(path)
    if not mesh:
        lines.append("missing %s" % path)
        continue
    have = mesh.get_editor_property("physics_asset")
    if have and not reset:
        lines.append("%s keeps %s" % (path, have.get_path_name()))
        continue
    pa = sub.create_physics_asset(mesh, True, 0)
    if not pa:
        lines.append("FAILED %s" % path)
        continue
    unreal.EditorAssetLibrary.save_asset(pa.get_path_name(), only_if_is_dirty=False)
    unreal.EditorAssetLibrary.save_asset(mesh.get_path_name(), only_if_is_dirty=False)
    lines.append("%s -> %s" % (path, pa.get_path_name()))
with open(unreal.Paths.project_saved_dir() + "make_ragdolls.log", "w") as f:
    f.write("\n".join(lines) + "\n")
