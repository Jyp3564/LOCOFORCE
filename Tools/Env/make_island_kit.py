"""Region 1's desert island kit (the user, 11-18: "지역 1 항구 대체" - a desert island in the current realistic look,
whose wood and stone the katana really cuts).

  /Game/EFP/Materials/M_EFP_Sand   the island's sand: the Pirate Stilt Village pack's sand (/Game/Cabin_Lake, T_sand_*)
                                   laid in world space, darkened to wet sand by the vertex colour's red (EFPStage paints
                                   the beach wet toward the waterline).
  Allow CPU Access                 on the meshes a cut splits for real (EFPLookMesh reads their LOD0 at runtime, which
                                   a cooked build only keeps with this flag): the log bundle and single log
                                   (WoodenProps), the island's plank deck and both rocks (Cabin_Lake).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_island_kit.py" -unattended -nosplash -nullrhi
Writes Saved/make_island_kit.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_Sand"
TEX = "/Game/Cabin_Lake/Textures/T_sand/"
CUTTABLE = [
    "/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog3",
    "/Game/WoodenProps/StaticMeshes/SingleParts/PillarLog1",
    "/Game/Cabin_Lake/Meshes/Modules/SM_Modules_plank_04",
    "/Game/Cabin_Lake/Meshes/rocks/SM_rock_01",
    "/Game/Cabin_Lake/Meshes/rocks/SM_rock_02",
]
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_island_kit.log", "w")

# ----- Sand -----
if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def sample(tex, uv, sampler, x, y):
    s = node(unreal.MaterialExpressionTextureSample, x, y)
    s.set_editor_property("texture", unreal.load_asset(TEX + tex))
    s.set_editor_property("sampler_type", sampler)
    MEL.connect_material_expressions(uv, "", s, "UVs")
    return s


# World-space UVs, 3 m tiles (the island mesh has none of its own)
wp = node(unreal.MaterialExpressionWorldPosition, -1400, 0)
mask = node(unreal.MaterialExpressionComponentMask, -1250, 0)
for ch, on in (("r", True), ("g", True), ("b", False), ("a", False)):
    mask.set_editor_property(ch, on)
MEL.connect_material_expressions(wp, "", mask, "")
uv = node(unreal.MaterialExpressionDivide, -1100, 0)
MEL.connect_material_expressions(mask, "", uv, "A")
uv.set_editor_property("const_b", 300.0)

col = sample("T_sand_D", uv, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, -300)
nrm = sample("T_sand_N", uv, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -800, 0)
orm = sample("T_sand_AORM", uv, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -800, 300)

# Wet sand toward the water: darker and glossier by the vertex colour's red
vc = node(unreal.MaterialExpressionVertexColor, -800, 600)
wet_col = node(unreal.MaterialExpressionMultiply, -500, -200)
MEL.connect_material_expressions(col, "RGB", wet_col, "A")
wet_col.set_editor_property("const_b", 0.45)
base = node(unreal.MaterialExpressionLinearInterpolate, -300, -300)
MEL.connect_material_expressions(col, "RGB", base, "A")
MEL.connect_material_expressions(wet_col, "", base, "B")
MEL.connect_material_expressions(vc, "R", base, "Alpha")
MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

rough = node(unreal.MaterialExpressionLinearInterpolate, -300, 300)
MEL.connect_material_expressions(orm, "G", rough, "A")
rough.set_editor_property("const_b", 0.25)
MEL.connect_material_expressions(vc, "R", rough, "Alpha")
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
MEL.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))

# ----- Meshes a cut splits for real -----
for p in CUTTABLE:
    m = unreal.load_asset(p)
    if not m:
        log.write("MISSING %s\n" % p)
        continue
    if not m.get_editor_property("allow_cpu_access"):
        m.set_editor_property("allow_cpu_access", True)
        eal.save_asset(p)
    log.write("cpu access %s\n" % p)
log.close()
