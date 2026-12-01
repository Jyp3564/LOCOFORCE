"""The sea's material: /Game/EFP/Materials/M_EFP_Ocean (the user, 11-18: a realistic sky and sea).

Opaque, glossy water: deep blue looking straight down, lighter sea-green toward grazing angles (Fresnel), and two
layers of Industrial Infrastructure's ocean normal map laid in world space at different scales and drifting different
ways, so the surface moves and doesn't tile visibly; the waves calm with distance (less shimmer at the horizon).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_ocean_material.py" -unattended -nosplash -nullrhi
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_Ocean"
NORMAL = "/Game/SD_Art/Industrial_Infrastructure/WaterEffects/Textures/T_OceanNormal"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_ocean.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
tex = unreal.load_asset(NORMAL)
log.write("normal %s\n" % tex)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def const3(r, g, b, x, y):
    n = node(unreal.MaterialExpressionConstant3Vector, x, y)
    n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
    return n


def const(v, x, y):
    n = node(unreal.MaterialExpressionConstant, x, y)
    n.set_editor_property("r", v)
    return n


# World-space UVs (cm -> tiles)
wp = node(unreal.MaterialExpressionWorldPosition, -1600, 200)
mask = node(unreal.MaterialExpressionComponentMask, -1400, 200)
mask.set_editor_property("r", True)
mask.set_editor_property("g", True)
mask.set_editor_property("b", False)
mask.set_editor_property("a", False)
MEL.connect_material_expressions(wp, "", mask, "")


def wave_layer(tile_cm, speed, y):
    div = node(unreal.MaterialExpressionDivide, -1200, y)
    MEL.connect_material_expressions(mask, "", div, "A")
    div.set_editor_property("const_b", tile_cm)
    pan = node(unreal.MaterialExpressionPanner, -1000, y)
    pan.set_editor_property("speed_x", speed[0])
    pan.set_editor_property("speed_y", speed[1])
    MEL.connect_material_expressions(div, "", pan, "Coordinate")
    smp = node(unreal.MaterialExpressionTextureSample, -800, y)
    smp.set_editor_property("texture", tex)
    smp.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MEL.connect_material_expressions(pan, "", smp, "UVs")
    return smp


big = wave_layer(2400.0, (0.012, 0.006), 0)
small = wave_layer(700.0, (-0.02, 0.015), 300)
add = node(unreal.MaterialExpressionAdd, -550, 150)
MEL.connect_material_expressions(big, "RGB", add, "A")
MEL.connect_material_expressions(small, "RGB", add, "B")
nrm = node(unreal.MaterialExpressionNormalize, -400, 150)
MEL.connect_material_expressions(add, "", nrm, "")

# Calmer with distance: blend toward flat (0,0,1) over 50..400 m from the camera
dist = node(unreal.MaterialExpressionPixelDepth, -600, 450)
fade = node(unreal.MaterialExpressionDivide, -450, 450)
MEL.connect_material_expressions(dist, "", fade, "A")
fade.set_editor_property("const_b", 40000.0)
sat = node(unreal.MaterialExpressionSaturate, -320, 450)
MEL.connect_material_expressions(fade, "", sat, "")
flat = const3(0.0, 0.0, 1.0, -320, 350)
calm = node(unreal.MaterialExpressionLinearInterpolate, -200, 250)
MEL.connect_material_expressions(nrm, "", calm, "A")
MEL.connect_material_expressions(flat, "", calm, "B")
MEL.connect_material_expressions(sat, "", calm, "Alpha")
MEL.connect_material_property(calm, "", unreal.MaterialProperty.MP_NORMAL)

# Colour: deep blue straight down, lighter toward grazing (Fresnel)
fres = node(unreal.MaterialExpressionFresnel, -400, -300)
fres.set_editor_property("exponent", 4.0)
fres.set_editor_property("base_reflect_fraction", 0.02)
deep = const3(0.004, 0.028, 0.055, -400, -500)
shallow = const3(0.03, 0.14, 0.17, -400, -400)
col = node(unreal.MaterialExpressionLinearInterpolate, -200, -400)
MEL.connect_material_expressions(deep, "", col, "A")
MEL.connect_material_expressions(shallow, "", col, "B")
MEL.connect_material_expressions(fres, "", col, "Alpha")
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)

MEL.connect_material_property(const(0.06, -200, -150), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(0.7, -200, -80), "", unreal.MaterialProperty.MP_SPECULAR)
MEL.connect_material_property(const(0.0, -200, -20), "", unreal.MaterialProperty.MP_METALLIC)

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
