"""Takes the hammer (the Melee Weapon Aura pack's demo maul, which went out with the pack on 2026-11-26) out of
/Game/EFP/Maps/EFP_ForgeCam, so the level holds no reference to it.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/drop_forge_cam_hammer.py" -unattended -nosplash -nullrhi
"""
import unreal

MAP = "/Game/EFP/Maps/EFP_ForgeCam"
log = open(unreal.Paths.project_saved_dir() + "drop_forge_cam_hammer.log", "w")
world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
gone = 0
for a in sub.get_all_level_actors():
    if isinstance(a, unreal.StaticMeshActor):
        m = a.static_mesh_component.static_mesh
        if m and "MeleeWeaponAura_VFX" in m.get_path_name():
            sub.destroy_actor(a)
            gone += 1
unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
log.write("removed %d\n" % gone)
log.close()
