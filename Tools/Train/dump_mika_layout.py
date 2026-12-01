"""Dumps how the Mika 3-161 locomotive's parts are laid out in the pack's showcase map (Maps/Overview), so the game's
flying train (EFPTrain) can be built from the same parts in the same places.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Train/dump_mika_layout.py" -unattended -nosplash -nullrhi
Writes Saved/mika_layout.json: per static mesh actor its label, mesh, world location / rotation / scale and the mesh's
local bounds (origin, extent), plus each mesh's bounds once.
"""
import json
import unreal

MAP = "/Game/KoreanRailroadMika3-161/Maps/Overview"
OUT = unreal.Paths.project_saved_dir() + "mika_layout.json"

world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
rows = []
meshes = {}
for a in actors:
    comp = a.static_mesh_component
    mesh = comp.static_mesh
    if not mesh:
        continue
    path = mesh.get_path_name()
    if "KoreanRailroadMika3-161" not in path:
        continue
    t = a.get_actor_transform()
    r = t.rotation.rotator()
    rows.append({
        "label": a.get_actor_label(),
        "mesh": path,
        "loc": [t.translation.x, t.translation.y, t.translation.z],
        "rot": [r.pitch, r.yaw, r.roll],
        "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z],
        "mats": [m.get_path_name() if m else None for m in comp.get_materials()],
    })
    if path not in meshes:
        b = mesh.get_bounds()
        meshes[path] = {"origin": [b.origin.x, b.origin.y, b.origin.z], "extent": [b.box_extent.x, b.box_extent.y, b.box_extent.z]}
with open(OUT, "w", encoding="utf-8") as f:
    json.dump({"actors": rows, "meshes": meshes}, f, indent=1)
unreal.log("mika layout: %d actors, %d meshes -> %s" % (len(rows), len(meshes), OUT))
