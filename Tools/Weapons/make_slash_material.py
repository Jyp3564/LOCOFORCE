"""Builds /Game/EFP/Weapons/Katana/M_KatanaSlash: the katana cut's crescent (drawn by AEFPPlayer on a procedural mesh
laid along the cut line), lit with MixedVFX's streaky sword-slash texture (from the user's NobleThief project,
/Game/Assets/VFX/MixedVFX).

The crescent mesh's UVs: U across it (0 inner edge, 1 outer edge), V along it (0 where the swing starts, 1 at the end).
Parameters, driven per frame by code: Reveal (0..1, how far along the swing has drawn), Fade (1..0), Color, Intensity.
Translucent (its own mask as opacity), unlit, two-sided.

Run headless:  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Weapons/make_slash_material.py"
"""
import unreal

DEST = "/Game/EFP/Weapons/Katana"
NAME = "M_KatanaSlash"
TEX = "/Game/Assets/VFX/MixedVFX/Textures/T_SwordSlash_01"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
path = DEST + "/" + NAME
if EAL.does_asset_exist(path):
    EAL.delete_asset(path)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)  # additive vanishes against bright sky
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
# U and V as plain scalars (dot with the unit axes: unambiguous types).
u_axis = node(unreal.MaterialExpressionConstant2Vector, -1400, -250, r=1.0, g=0.0)
v_axis = node(unreal.MaterialExpressionConstant2Vector, -1400, 250, r=0.0, g=1.0)
across = node(unreal.MaterialExpressionDotProduct, -1200, -150)
link(uv, "", across, "A")
link(u_axis, "", across, "B")
along = node(unreal.MaterialExpressionDotProduct, -1200, 150)
link(uv, "", along, "A")
link(v_axis, "", along, "B")

# The streaks run along the crescent and drift down it. The texture is bright only in its middle band (0.3-0.7 across),
# so the crescent's width maps onto that band.
band = node(unreal.MaterialExpressionMultiply, -1150, 250, const_b=0.4)
link(across, "", band, "A")
band_off = node(unreal.MaterialExpressionAdd, -1050, 250, const_b=0.3)
link(band, "", band_off, "A")
time = node(unreal.MaterialExpressionTime, -1150, 450)
drift = node(unreal.MaterialExpressionMultiply, -1050, 450, const_b=-1.5)
link(time, "", drift, "A")
along_drift = node(unreal.MaterialExpressionAdd, -950, 450)
link(along, "", along_drift, "A")
link(drift, "", along_drift, "B")
band_uv = node(unreal.MaterialExpressionAppendVector, -850, 300)
link(band_off, "", band_uv, "A")
link(along_drift, "", band_uv, "B")
tex = node(unreal.MaterialExpressionTextureSample, -700, 350, texture=unreal.load_asset(TEX))
link(band_uv, "", tex, "UVs")

# Reveal: lit up to Reveal along the swing, a short soft front.
reveal = node(unreal.MaterialExpressionScalarParameter, -1200, 600, parameter_name="Reveal", default_value=1.0)
ahead = node(unreal.MaterialExpressionSubtract, -950, 600)
link(reveal, "", ahead, "A")
link(along, "", ahead, "B")
sharp = node(unreal.MaterialExpressionMultiply, -750, 600, const_b=12.0)
link(ahead, "", sharp, "A")
reveal_mask = node(unreal.MaterialExpressionSaturate, -560, 600)
link(sharp, "", reveal_mask, "")

# Brighter along the outer (leading) edge: 0.35 at the inner edge up to 1 at the outer.
edge_k = node(unreal.MaterialExpressionMultiply, -1050, -150, const_b=0.65)
link(across, "", edge_k, "A")
edge = node(unreal.MaterialExpressionAdd, -950, -150, const_b=0.35)
link(edge_k, "", edge, "A")

color = node(unreal.MaterialExpressionVectorParameter, -750, -400, parameter_name="Color",
             default_value=unreal.LinearColor(0.25, 0.6, 1.0, 1.0))
intensity = node(unreal.MaterialExpressionScalarParameter, -750, -250, parameter_name="Intensity", default_value=3.0)
fade = node(unreal.MaterialExpressionScalarParameter, -560, 800, parameter_name="Fade", default_value=1.0)

m1 = node(unreal.MaterialExpressionMultiply, -500, -300)
link(color, "", m1, "A")
link(intensity, "", m1, "B")
# The streaks: whichever of red/alpha holds them, over a faint floor so the crescent's body always shows.
streak = node(unreal.MaterialExpressionMax, -560, 250)
link(tex, "R", streak, "A")
link(tex, "A", streak, "B")
streak_k = node(unreal.MaterialExpressionMultiply, -480, 250, const_b=0.8)
link(streak, "", streak_k, "A")
streak_f = node(unreal.MaterialExpressionAdd, -400, 250, const_b=0.2)
link(streak_k, "", streak_f, "A")
m2 = node(unreal.MaterialExpressionMultiply, -500, 100)
link(streak_f, "", m2, "A")
link(edge, "", m2, "B")
m3 = node(unreal.MaterialExpressionMultiply, -320, 300)
link(m2, "", m3, "A")
link(reveal_mask, "", m3, "B")
m4 = node(unreal.MaterialExpressionMultiply, -160, 400)
link(m3, "", m4, "A")
link(fade, "", m4, "B")
out = node(unreal.MaterialExpressionMultiply, 0, 0)
link(m1, "", out, "A")
link(m4, "", out, "B")
MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
# Opacity: the same mask, a little boosted so the crescent's body reads as a solid blue streak.
opacity = node(unreal.MaterialExpressionMultiply, 0, 300, const_b=2.5)
link(m4, "", opacity, "A")
opacity_sat = node(unreal.MaterialExpressionSaturate, 160, 300)
link(opacity, "", opacity_sat, "")
MEL.connect_material_property(opacity_sat, "", unreal.MaterialProperty.MP_OPACITY)

MEL.recompile_material(mat)
EAL.save_loaded_asset(mat, False)
unreal.log("make_slash_material done: " + mat.get_path_name())
