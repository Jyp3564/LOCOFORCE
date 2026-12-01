"""Prints what the user has set for the 강화 NPC's hammer: the ForgeHammer socket on her skeleton and the Hammer
component of BP_ForgeNpcRig (its mesh and its place on the socket). Reads only.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/dump_forge_npc.py" -unattended -nosplash -nullrhi
"""
import unreal

mesh = unreal.load_asset("/Game/IdaFaber/Meshes/Girl/SK_MechanicGirl_01")
skeleton = mesh.get_editor_property("skeleton")
unreal.log("EFPFORGE skeleton %s" % skeleton.get_path_name())
found = False
for i in range(mesh.num_sockets()):
    s = mesh.get_socket_by_index(i)
    if str(s.get_editor_property("socket_name")) != "ForgeHammer":
        continue
    found = True
    unreal.log("EFPFORGE socket ForgeHammer on %s: loc %s rot %s scale %s (outer %s)" % (
        s.get_editor_property("bone_name"), s.get_editor_property("relative_location"),
        s.get_editor_property("relative_rotation"), s.get_editor_property("relative_scale"), s.get_outer().get_name()))
if not found:
    unreal.log("EFPFORGE socket ForgeHammer: NONE")

cls = unreal.load_class(None, "/Game/EFP/Dev/BP_ForgeNpcRig.BP_ForgeNpcRig_C")
cdo = unreal.get_default_object(cls)
hammer = cdo.get_editor_property("hammer")
body = cdo.get_editor_property("body")
unreal.log("EFPFORGE bp hammer mesh %s on socket '%s': loc %s rot %s scale %s" % (
    hammer.get_editor_property("static_mesh").get_path_name() if hammer.get_editor_property("static_mesh") else None,
    hammer.get_attach_socket_name(), hammer.get_editor_property("relative_location"),
    hammer.get_editor_property("relative_rotation"), hammer.get_editor_property("relative_scale3d")))
unreal.log("EFPFORGE bp body mesh %s; preview time %s play %s target %s" % (
    body.get_skeletal_mesh_asset().get_path_name() if body.get_skeletal_mesh_asset() else None,
    cdo.get_editor_property("preview_time"), cdo.get_editor_property("play"), cdo.get_editor_property("preview_target")))


def v(x):
    return "(%.3f, %.3f, %.3f)" % (x.x, x.y, x.z)


def r(x):
    return "(P %.3f, Y %.3f, R %.3f)" % (x.pitch, x.yaw, x.roll)


unreal.log("EFPFORGE short: hammer on socket loc %s rot %s scale %s" % (
    v(hammer.get_editor_property("relative_location")), r(hammer.get_editor_property("relative_rotation")), v(hammer.get_editor_property("relative_scale3d"))))
for i in range(mesh.num_sockets()):
    s = mesh.get_socket_by_index(i)
    if str(s.get_editor_property("socket_name")) == "ForgeHammer":
        unreal.log("EFPFORGE short: socket on %s loc %s rot %s scale %s" % (
            s.get_editor_property("bone_name"), v(s.get_editor_property("relative_location")),
            r(s.get_editor_property("relative_rotation")), v(s.get_editor_property("relative_scale"))))
