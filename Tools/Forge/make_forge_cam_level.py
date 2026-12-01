"""The upgrade scene as a level (2026-11-26, the user: "레벨에다가 띄워줘, 할머니까지 포함해서 - 카메라 위치 잡아줄게"):
/Game/EFP/Maps/EFP_ForgeCam, laid out from Saved/ForgeScene.json (the game's -EFPForgeDump: the deck, the anvil, the
NPC and her hammer, the character with her foot on the anvil, the katana where it lies, the camera), in the rail's own
frame (the rail start at the origin, X toward the island, Y right, Z up). The camera is the actor "ForgeCamera" (its
Fov as the game's); the user moves it, and the game's ForgeCam* are worked out from where it ends up.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/make_forge_cam_level.py" -unattended -nosplash -nullrhi
Writes Saved/make_forge_cam_level.log. Run again to lay it out afresh (the map is rebuilt; ForgeCamera too).
"""
import json
import os
import unreal

MAP = "/Game/EFP/Maps/EFP_ForgeCam"
MI_DIR = "/Game/EFP/Dev/ForgeCam"
saved = unreal.Paths.project_saved_dir()
log = open(saved + "make_forge_cam_level.log", "w")
data = json.load(open(os.path.join(saved, "ForgeScene.json"), encoding="utf-8"))
eal = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)


def xf(a):
    return unreal.Transform(unreal.Vector(a[0], a[1], a[2]), unreal.Rotator(roll=a[5], pitch=a[3], yaw=a[4]), unreal.Vector(a[6], a[7], a[8]))


tints = {}


def tint(parent, color):
    key = (parent, tuple(round(c, 3) for c in color))
    if key in tints:
        return tints[key]
    name = "MI_ForgeCam_Tint_%d" % len(tints)
    path = MI_DIR + "/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(parent))
    MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*color))
    eal.save_loaded_asset(mi)
    tints[key] = mi
    return mi


def place(cls, t, label, folder):
    a = actors.spawn_actor_from_class(cls, t.translation, t.rotation.rotator())
    a.set_actor_scale3d(t.scale3d)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


n = 0
npc_actor = None
hammer_actor = None
for i, it in enumerate(data["items"]):
    t = xf(it["xf"])
    asset = unreal.load_asset(it["asset"])
    if asset is None:
        log.write("missing %s\n" % it["asset"])
        continue
    kind = it["kind"]
    if kind in ("static", "katana"):
        a = place(unreal.StaticMeshActor, t, "Katana" if kind == "katana" else "Deck_%03d" % i, "Forge" if kind == "katana" else "Deck")
        c = a.static_mesh_component
        c.set_static_mesh(asset)
        if it.get("material"):
            m = tint(it["material"], it["color"]) if it.get("color") else unreal.load_asset(it["material"])
            if m:
                c.set_material(0, m)
        if "Anvil" in it["asset"] or "maul" in it["asset"]:
            a.set_actor_label("Anvil" if "Anvil" in it["asset"] else "Hammer")
            if "maul" in it["asset"]:
                hammer_actor = a
            a.set_folder_path("Forge")
    else:
        a = place(unreal.SkeletalMeshActor, t, "Npc" if kind == "npc" else "Character", "Forge")
        if kind == "npc":
            npc_actor = a
        c = a.skeletal_mesh_component
        c.set_skeletal_mesh_asset(asset)
        if it.get("anim"):
            anim = unreal.load_asset(it["anim"])
            c.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
            d = unreal.SingleAnimationPlayData()
            d.set_editor_property("anim_to_play", anim)
            d.set_editor_property("saved_position", float(it.get("animTime", 0.0)))
            d.set_editor_property("saved_play_rate", 0.0 if kind == "character" else 1.0)
            d.set_editor_property("saved_looping", True)
            d.set_editor_property("saved_playing", False)
            c.set_editor_property("animation_data", d)
            try:
                c.set_update_animation_in_editor(True)
            except Exception as e:
                log.write("update in editor: %s\n" % e)
    n += 1

# the hammer in her hand (as the game holds it)
if npc_actor and hammer_actor:
    hammer_actor.attach_to_actor(npc_actor, "hand_l", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)

# the camera as the game has it now
cam = place(unreal.CameraActor, xf(data["camera"]), "ForgeCamera", "Forge")
cc = cam.camera_component
cc.set_editor_property("field_of_view", float(data["fov"]))
cc.set_editor_property("aspect_ratio", 16.0 / 9.0)
cc.set_editor_property("constrain_aspect_ratio", True)

# light enough to see by (the game's own sky, sea and lights are not in this level)
sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(roll=0, pitch=-50, yaw=120))
sun.set_folder_path("Light")
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 800), unreal.Rotator())
sky.set_folder_path("Light")
sky.light_component.set_editor_property("real_time_capture", True)
atm = actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator())
atm.set_folder_path("Light")

unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
log.write("placed %d, camera %s fov %s\n" % (n, data["camera"], data["fov"]))
log.write("done\n")
log.close()
