"""Signal lamps: /Game/EFP/Materials/M_EFP_Lamp (2026-11-19, the launch deck's lights, AEFPLaunchRail::BuildDressing).

Unlit and opaque, so the anime look passes it through untouched (no ink line, no cel shading) and it reads as a light.
A flash that fades runs along a row of lamps: each lamp's phase comes from the instanced mesh's custom data 0 (0 at the
deck's start, toward 1 at its lip), so a pulse sweeps toward the island every 1 / Speed seconds. Base is how lit a lamp
stays between flashes (1 = steady). Like the anime sky and sea it divides by the pre-exposure, so a lamp shows the
brightness written here whatever the exposure does. Parameters: Color, Intensity, Base, Speed, Sharp.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_lamp_material.py" -unattended -nosplash -nullrhi
Writes Saved/make_lamp_material.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_Lamp"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_lamp_material.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("used_with_instanced_static_meshes", True)

y = [-600]


def node(cls, x=-700):
    y[0] += 120
    return MEL.create_material_expression(mat, cls, x, y[0])


def scalar(name, value):
    n = node(unreal.MaterialExpressionScalarParameter)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


color = node(unreal.MaterialExpressionVectorParameter)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.72, 0.3, 1.0))
phase = node(unreal.MaterialExpressionPerInstanceCustomData)
phase.set_editor_property("data_index", 0)
inputs = [
    ("Color", color),
    ("Phase", phase),
    ("Time", node(unreal.MaterialExpressionTime)),
    ("Intensity", scalar("Intensity", 1.6)),
    ("Base", scalar("Base", 0.25)),
    ("Speed", scalar("Speed", 0.7)),
    ("Sharp", scalar("Sharp", 5.0)),
]
c = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
c.set_editor_property("description", "EFP lamp")
ins = []
for name, _ in inputs:
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    ins.append(ci)
c.set_editor_property("inputs", ins)
c.set_editor_property("code", r"""
float ph = frac(Time * Speed - Phase);
float k = lerp(Base, 1.0, pow(1.0 - ph, Sharp));
return Color.rgb * Intensity * k * min(View.OneOverPreExposure, 256.0);
""")
for name, src in inputs:
    out = "RGB" if name == "Color" else ""
    log.write("%s connected: %s\n" % (name, MEL.connect_material_expressions(src, out, c, name)))
log.write("output %s\n" % MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
