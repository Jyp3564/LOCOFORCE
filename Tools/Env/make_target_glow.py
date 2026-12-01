"""A glowing overlay: /Game/EFP/Materials/M_EFP_TargetGlow. Made for the villains' glow (the user, 11-18: "몸에서 빛도
내면 유저들이 찾기도 쉬울 것 같아"), which was taken off them again on 11-19; it now lights the hazard bands on the
banded supports and drums (AEFPDamageableBody::AddAimGlow: faint, and pulsing bright while the aim is on them).

An overlay material (drawn over the mesh's own materials, which stay untouched): additive and unlit, a rim of
light brightest at the silhouette (Fresnel) over a faint glow on the whole body, breathing slowly. Parameters: Color,
Intensity, Body, PulseSpeed.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_target_glow.py" -unattended -nosplash -nullrhi
Writes Saved/make_target_glow.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_TargetGlow"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_target_glow.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("used_with_skeletal_mesh", True)  # (a game build can't compile it for one on the fly)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(name, value, x, y):
    n = node(unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


color = node(unreal.MaterialExpressionVectorParameter, -900, -200)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(0.2, 1.0, 0.6, 1.0))
intensity = scalar("Intensity", 9.0, -900, 0)  # reads in full daylight, the body still shows through
body = scalar("Body", 0.03, -900, 120)        # the faint glow over the whole body
speed = scalar("PulseSpeed", 0.45, -900, 300)  # breaths per second

# Rim: Fresnel, sharpened a little, plus the faint body glow
fres = node(unreal.MaterialExpressionFresnel, -700, 60)
fres.set_editor_property("exponent", 3.0)
fres.set_editor_property("base_reflect_fraction", 0.0)
rim = node(unreal.MaterialExpressionAdd, -500, 80)
MEL.connect_material_expressions(fres, "", rim, "A")
MEL.connect_material_expressions(body, "", rim, "B")

# Breathing: 0.75 + 0.25 sin(2 pi t speed)
time = node(unreal.MaterialExpressionTime, -900, 420)
tspd = node(unreal.MaterialExpressionMultiply, -700, 380)
MEL.connect_material_expressions(time, "", tspd, "A")
MEL.connect_material_expressions(speed, "", tspd, "B")
sine = node(unreal.MaterialExpressionSine, -550, 380)
sine.set_editor_property("period", 1.0)
MEL.connect_material_expressions(tspd, "", sine, "")
half = node(unreal.MaterialExpressionMultiply, -420, 380)
MEL.connect_material_expressions(sine, "", half, "A")
half.set_editor_property("const_b", 0.25)
pulse = node(unreal.MaterialExpressionAdd, -300, 380)
MEL.connect_material_expressions(half, "", pulse, "A")
pulse.set_editor_property("const_b", 0.75)

m1 = node(unreal.MaterialExpressionMultiply, -300, -100)
MEL.connect_material_expressions(color, "RGB", m1, "A")
MEL.connect_material_expressions(intensity, "", m1, "B")
m2 = node(unreal.MaterialExpressionMultiply, -150, 0)
MEL.connect_material_expressions(m1, "", m2, "A")
MEL.connect_material_expressions(rim, "", m2, "B")
m3 = node(unreal.MaterialExpressionMultiply, 0, 100)
MEL.connect_material_expressions(m2, "", m3, "A")
MEL.connect_material_expressions(pulse, "", m3, "B")
MEL.connect_material_property(m3, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
