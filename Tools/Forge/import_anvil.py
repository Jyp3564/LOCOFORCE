"""The upgrade scene's anvil (the user's anvil-low-poly.zip, 2026-11-26; unpacked to SourceArt/Anvil):
/Game/EFP/Forge/SM_Anvil with its PBR textures (base colour, normal, roughness, metallic, AO) on M_EFP_Anvil.
Scaled on import so it stands AnvilHeight cm tall (the FBX's own units are not known); its pivot is moved to the
middle of its foot by the import's offset (AEFPForge stands it on the deck at its origin).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Forge/import_anvil.py" -unattended -nosplash -nullrhi
Writes Saved/import_anvil.log. Run again to re-import (it keeps nothing it made).
"""
import os
import unreal

ANVIL_HEIGHT = 60.0  # cm
SRC = os.path.join(unreal.Paths.project_dir(), "SourceArt", "Anvil")
DST = "/Game/EFP/Forge"
eal = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
log = open(unreal.Paths.project_saved_dir() + "import_anvil.log", "w")


def task(file, dest, name, options=None):
    t = unreal.AssetImportTask()
    t.filename = file
    t.destination_path = dest
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    if options:
        t.options = options
    tools.import_asset_tasks([t])
    return [str(p) for p in t.imported_object_paths]


# --- textures
TEX = {
    "BaseColor": ("Material.001_BaseColor.png", True, None),
    "Normal": ("Material.001_Normal.png", False, unreal.TextureCompressionSettings.TC_NORMALMAP),
    "Roughness": ("Material.001_Roughness.png", False, unreal.TextureCompressionSettings.TC_MASKS),
    "Metallic": ("Material.001_Metallic.png", False, unreal.TextureCompressionSettings.TC_MASKS),
    "AO": ("Material.001_ambient_occlusion.png", False, unreal.TextureCompressionSettings.TC_MASKS),
}
tex = {}
for key, (file, srgb, comp) in TEX.items():
    paths = task(os.path.join(SRC, "textures", file), DST + "/Textures", "T_Anvil_" + key)
    t = unreal.load_asset(DST + "/Textures/T_Anvil_" + key)
    t.set_editor_property("srgb", srgb)
    if comp is not None:
        t.set_editor_property("compression_settings", comp)
    t.set_editor_property("max_texture_size", 2048)
    eal.save_loaded_asset(t)
    tex[key] = t
    log.write("texture %s: %s\n" % (key, paths))

# --- material
MPATH = DST + "/M_EFP_Anvil"
if eal.does_asset_exist(MPATH):
    mat = unreal.load_asset(MPATH)
    MEL.delete_all_material_expressions(mat)
else:
    mat = tools.create_asset("M_EFP_Anvil", DST, unreal.Material, unreal.MaterialFactoryNew())


def sample(key, x, y, kind):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    n.set_editor_property("texture", tex[key])
    n.set_editor_property("sampler_type", kind)
    return n


S = unreal.MaterialSamplerType
MEL.connect_material_property(sample("BaseColor", -500, -300, S.SAMPLERTYPE_COLOR), "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(sample("Normal", -500, 300, S.SAMPLERTYPE_NORMAL), "RGB", unreal.MaterialProperty.MP_NORMAL)
MEL.connect_material_property(sample("Roughness", -500, 0, S.SAMPLERTYPE_MASKS), "R", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(sample("Metallic", -500, -150, S.SAMPLERTYPE_MASKS), "R", unreal.MaterialProperty.MP_METALLIC)
MEL.connect_material_property(sample("AO", -500, 150, S.SAMPLERTYPE_MASKS), "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
MEL.recompile_material(mat)
eal.save_loaded_asset(mat)

# --- mesh: once as it comes to measure it, then again scaled to ANVIL_HEIGHT
def mesh_options(scale):
    o = unreal.FbxImportUI()
    o.import_mesh = True
    o.import_as_skeletal = False
    o.import_materials = False
    o.import_textures = False
    o.import_animations = False
    o.static_mesh_import_data.combine_meshes = True
    o.static_mesh_import_data.import_uniform_scale = scale
    o.static_mesh_import_data.auto_generate_collision = False
    return o


task(os.path.join(SRC, "source", "anvil_low.fbx"), DST, "SM_Anvil", mesh_options(1.0))
mesh = unreal.load_asset(DST + "/SM_Anvil")
b = mesh.get_bounding_box()
h = b.max.z - b.min.z
scale = ANVIL_HEIGHT / h if h > 0.01 else 1.0
log.write("as imported: min %s max %s (height %.2f) -> scale %.4f\n" % (b.min, b.max, h, scale))
task(os.path.join(SRC, "source", "anvil_low.fbx"), DST, "SM_Anvil", mesh_options(scale))
mesh = unreal.load_asset(DST + "/SM_Anvil")
for i in range(len(mesh.static_materials)):
    mesh.set_material(i, mat)
b = mesh.get_bounding_box()
log.write("scaled: min %s max %s\n" % (b.min, b.max))
eal.save_loaded_asset(mesh)
log.write("done\n")
log.close()
