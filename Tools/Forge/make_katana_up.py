"""SM_Katana_Up (2026-11-26): the katana stood up its +Z, for the Melee Weapon Aura pack's systems, which draw and
spark along their weapon's Z (the pack's demo weapons stand up). UEFPWeaponAura feeds this to a system turned -90
in pitch on the sword (SM_Katana lies along +X), so what the system draws lies on the sword in hand. Same pivot,
same material slots.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/make_katana_up.py" -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi
Writes Saved/make_katana_up.log.
"""
import unreal

SRC = "/Game/EFP/Weapons/Katana/SM_Katana"
DST = "/Game/EFP/Weapons/Katana/SM_Katana_Up"
eal = unreal.EditorAssetLibrary
A = unreal.GeometryScript_AssetUtils
log = open(unreal.Paths.project_saved_dir() + "make_katana_up.log", "w")

if not eal.does_asset_exist(DST):
    eal.duplicate_asset(SRC, DST)
up = unreal.load_asset(DST)
dm = unreal.DynamicMesh()
A.copy_mesh_from_static_mesh(unreal.load_asset(SRC), dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
# +X -> +Z: a pitch of +90 (UE pitches the nose up)
unreal.GeometryScript_MeshTransforms.transform_mesh(dm, unreal.Transform(rotation=unreal.Rotator(roll=0.0, pitch=90.0, yaw=0.0)))
A.copy_mesh_to_static_mesh(dm, up, unreal.GeometryScriptCopyMeshToAssetOptions(), unreal.GeometryScriptMeshWriteLOD())
b = up.get_bounding_box()
log.write("SM_Katana_Up bounds: %s .. %s\n" % (b.min, b.max))
eal.save_loaded_asset(up)
log.write("done\n")
log.close()
