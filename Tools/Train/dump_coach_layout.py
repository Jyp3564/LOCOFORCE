"""Dumps how the Korean presidential coach's parts are laid out in the pack's showcase map
(/Game/PresidentialCoach/Maps/Overview), so the train's last car (EFPTrain) can be built from the same parts in the
same places (as dump_mika_layout.py did for the locomotive).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Train/dump_coach_layout.py" -unattended -nosplash -nullrhi
Writes Saved/coach_layout.json: per static mesh actor its label, mesh, world location / rotation / scale, materials and
world bounds; the lights (class, place, intensity, colour, radius); every other actor's class; each mesh's bounds once.
"""
import json
import unreal

MAP = "/Game/PresidentialCoach/Maps/Overview"
OUT = unreal.Paths.project_saved_dir() + "coach_layout.json"

world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
rows, lights, others, meshes = [], [], {}, {}
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    t = a.get_actor_transform()
    r = t.rotation.rotator()
    where = {"label": a.get_actor_label(), "loc": [t.translation.x, t.translation.y, t.translation.z],
             "rot": [r.pitch, r.yaw, r.roll], "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}
    comps = a.get_components_by_class(unreal.StaticMeshComponent)
    took = False
    for comp in comps:
        mesh = comp.static_mesh
        if not mesh:
            continue
        took = True
        path = mesh.get_path_name()
        ct = comp.get_world_transform()
        cr = ct.rotation.rotator()
        origin, extent = a.get_actor_bounds(False)
        rows.append({"label": a.get_actor_label(), "class": a.get_class().get_name(), "mesh": path,
                     "loc": [ct.translation.x, ct.translation.y, ct.translation.z], "rot": [cr.pitch, cr.yaw, cr.roll],
                     "scale": [ct.scale3d.x, ct.scale3d.y, ct.scale3d.z],
                     "mats": [m.get_path_name() if m else None for m in comp.get_materials()],
                     "bounds": [[origin.x - extent.x, origin.y - extent.y, origin.z - extent.z],
                                [origin.x + extent.x, origin.y + extent.y, origin.z + extent.z]],
                     "folder": str(a.get_folder_path()), "visible": bool(comp.is_visible())})
        if path not in meshes:
            b = mesh.get_bounds()
            meshes[path] = {"origin": [b.origin.x, b.origin.y, b.origin.z], "extent": [b.box_extent.x, b.box_extent.y, b.box_extent.z]}
    for comp in a.get_components_by_class(unreal.LightComponent):
        took = True
        c = comp.get_editor_property("light_color")
        row = dict(where)
        row.update({"class": comp.get_class().get_name(), "intensity": comp.get_editor_property("intensity"),
                    "color": [c.r, c.g, c.b]})
        ct = comp.get_world_transform()
        row["loc"] = [ct.translation.x, ct.translation.y, ct.translation.z]
        for prop in ("attenuation_radius", "source_radius", "intensity_units", "outer_cone_angle", "source_width", "source_height"):
            try:
                row[prop] = str(comp.get_editor_property(prop))
            except Exception:  # noqa: BLE001
                pass
        lights.append(row)
    if not took:
        others[a.get_class().get_name()] = others.get(a.get_class().get_name(), 0) + 1
with open(OUT, "w", encoding="utf-8") as f:
    json.dump({"actors": rows, "lights": lights, "others": others, "meshes": meshes}, f, indent=1)
unreal.log("coach layout: %d mesh components, %d lights -> %s" % (len(rows), len(lights), OUT))
