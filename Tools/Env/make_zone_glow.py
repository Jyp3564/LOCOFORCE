"""The work zone's glowing border: /Game/EFP/Materials/M_EFP_ZoneGlow (the user, 2026-11-26: the yellow square
under the structures should shine, so it reads from far away - "vfx로 처리").

Additive and unlit, on plain boxes the stage stands on the painted border (AEFPStage::PaintZone): a curtain of
light rising from each line, brightest at the paint and gone Height above it, breathing slowly, with thin bands of
light climbing it; and flat strips over the paint (Height huge: no fade) for the view from above. The height is read
from the world position, so any box will do. Drawn after depth of field, past the anime look's post material - that
one repaints the frame from the base colours and would flatten a glow drawn before it.

Parameters: Color, Intensity, BaseZ (the ground, world cm), Height (cm), Falloff, PulseSpeed, Bands, BandSpeed, BandGain.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_zone_glow.py" -unattended -nosplash -nullrhi
Writes Saved/make_zone_glow.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_ZoneGlow"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_zone_glow.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", False)
try:
    mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_DOF)
    log.write("after depth of field\n")
except Exception as e:  # (the glow would then be drawn before the anime look's post material)
    log.write("translucency pass not set: %s\n" % e)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(name, value, y):
    n = node(unreal.MaterialExpressionScalarParameter, -900, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


color = node(unreal.MaterialExpressionVectorParameter, -900, -300)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.62, 0.08, 1.0))

CODE = """
// how far up the curtain this pixel is (0 at the paint, 1 at the top)
float h = (WorldPos.z - BaseZ) / max(Height, 1.0);
float fade = pow(saturate(1.0 - h), Falloff) * step(-0.05, h);
// breathing, and thin bands of light climbing
float breath = 0.85 + 0.15 * sin(6.2831853 * T * PulseSpeed);
float s = frac(h * Bands - T * BandSpeed);
float band = pow(1.0 - abs(2.0 * s - 1.0), 8.0) * BandGain;
return Color * (Intensity * fade * (breath + band));
"""
inputs = [
    ("WorldPos", (node(unreal.MaterialExpressionWorldPosition, -900, -150), "")),
    ("T", (node(unreal.MaterialExpressionTime, -900, -60), "")),
    ("Color", (color, "RGB")),
    ("Intensity", (scalar("Intensity", 4.0, 40), "")),
    ("BaseZ", (scalar("BaseZ", 0.0, 120), "")),
    ("Height", (scalar("Height", 220.0, 200), "")),
    ("Falloff", (scalar("Falloff", 2.2, 280), "")),
    ("PulseSpeed", (scalar("PulseSpeed", 0.4, 360), "")),
    ("Bands", (scalar("Bands", 2.0, 440), "")),
    ("BandSpeed", (scalar("BandSpeed", 0.35, 520), "")),
    ("BandGain", (scalar("BandGain", 0.6, 600), "")),
]
c = node(unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
c.set_editor_property("description", "EFP zone glow")
ins = []
for name, _ in inputs:
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    ins.append(ci)
c.set_editor_property("inputs", ins)
c.set_editor_property("code", CODE)
log.write("inputs connected: %s\n" % [MEL.connect_material_expressions(src[0], src[1], c, name) for name, src in inputs])
log.write("output %s\n" % MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
