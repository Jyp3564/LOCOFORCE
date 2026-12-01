"""Builds /Game/EFP/Weapons/Katana/M_KatanaSwingTrail: the strip the katana's blade sweeps while it swings (drawn by
AEFPPlayer on a procedural mesh fixed to the body, so the lunge does not stretch it - the user, 2026-11-24: the trail
only while the blade swings).

The strip's UVs: U across it (0 the blade's inner end, 1 its tip), V along it (0 the oldest sample, 1 the newest).
Vertex alpha: the sample's age (1 new .. 0 gone). Parameters: Color, Intensity, Opacity.
Translucent (additive washes out on the bright sand and sky), unlit, two-sided.

Run headless:  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Weapons/make_swing_trail_material.py"
(forward slashes in the -script path)
"""
import unreal

DEST = "/Game/EFP/Weapons/Katana"
NAME = "M_KatanaSwingTrail"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
path = DEST + "/" + NAME
if EAL.does_asset_exist(path):
    EAL.delete_asset(path)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)


def node(cls, x, y, **props):
    n = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("could not connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


uv = node(unreal.MaterialExpressionTextureCoordinate, -1400, 0)
u_axis = node(unreal.MaterialExpressionConstant2Vector, -1400, -250, r=1.0, g=0.0)
v_axis = node(unreal.MaterialExpressionConstant2Vector, -1400, 250, r=0.0, g=1.0)
across = node(unreal.MaterialExpressionDotProduct, -1200, -150)
link(uv, "", across, "A")
link(u_axis, "", across, "B")
along = node(unreal.MaterialExpressionDotProduct, -1200, 150)
link(uv, "", along, "A")
link(v_axis, "", along, "B")

# Brightest at the tip, falling off toward the blade's inner end (across squared).
edge = node(unreal.MaterialExpressionMultiply, -1000, -150)
link(across, "", edge, "A")
link(across, "", edge, "B")
# A crisp leading edge: the newest end of the strip at full strength, the rest by its age (vertex alpha).
vc = node(unreal.MaterialExpressionVertexColor, -1200, 450)
mask = node(unreal.MaterialExpressionMultiply, -800, 100)
link(edge, "", mask, "A")
link(vc, "A", mask, "B")

color = node(unreal.MaterialExpressionVectorParameter, -800, -400, parameter_name="Color",
             default_value=unreal.LinearColor(1.0, 0.9, 0.9, 1.0))
intensity = node(unreal.MaterialExpressionScalarParameter, -800, -250, parameter_name="Intensity", default_value=2.0)
emit = node(unreal.MaterialExpressionMultiply, -500, -300)
link(color, "", emit, "A")
link(intensity, "", emit, "B")
MEL.connect_material_property(emit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

opacity_k = node(unreal.MaterialExpressionScalarParameter, -800, 300, parameter_name="Opacity", default_value=0.9)
op = node(unreal.MaterialExpressionMultiply, -500, 150)
link(mask, "", op, "A")
link(opacity_k, "", op, "B")
op_sat = node(unreal.MaterialExpressionSaturate, -300, 150)
link(op, "", op_sat, "")
MEL.connect_material_property(op_sat, "", unreal.MaterialProperty.MP_OPACITY)

MEL.recompile_material(mat)
EAL.save_loaded_asset(mat, False)
unreal.log("EFPSWING made " + mat.get_path_name())
