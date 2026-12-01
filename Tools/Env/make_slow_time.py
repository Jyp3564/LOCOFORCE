"""Grandma's slow time on screen (the user, 2026-11-26, after a reference of anime time-stop scenes):
/Game/EFP/Materials/M_EFP_SlowTime, a post-process material the game mode drives (AEFPGameMode::UpdateSlowTimeFx).

  - Invert (0..1): the picture's colours turned negative (the moment it starts).
  - Blur (0..1), Center (screen UV) and Spread (0..1): a zoom blur streaking toward the caster, reaching Spread of
    the way across the screen - spreading out from her as it starts, gathering back into her as it ends.
  - Dim (0..1): while it lasts, the picture darker and less saturated...
  - Waves (0..1): ...with a few faint white wavy lines drifting slowly across it.

After tonemapping, so the negative is the picture's own (and drawn over the anime look's).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_slow_time.py" -unattended -nosplash -nullrhi
Writes Saved/make_slow_time.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_SlowTime"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_slow_time.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
mat.set_editor_property("blendable_priority", 50)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(name, value, x, y):
    n = node(unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


scene = node(unreal.MaterialExpressionSceneTexture, -900, -300)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
uv = node(unreal.MaterialExpressionScreenPosition, -900, -100)
center = node(unreal.MaterialExpressionVectorParameter, -900, 50)
center.set_editor_property("parameter_name", "Center")
center.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.0, 0.0))
params = [scalar(n, 0.0, -900, 200 + 90 * i) for i, n in enumerate(("Invert", "Blur", "Spread", "Dim", "Waves"))]
time = node(unreal.MaterialExpressionTime, -900, 600)

c = node(unreal.MaterialExpressionCustom, -400, 0)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
c.set_editor_property("description", "SlowTime")
code = r"""
float2 d = Center.xy - UV;
float3 sharp = SceneTextureLookup(ViewportUVToSceneTextureUV(UV, 14), 14, false).rgb;
float3 col = 0;
const int N = 12;
// the zoom blur: samples toward the caster (Blur: how long the streaks)...
for (int i = 0; i < N; i++)
{
    float2 s = UV + d * (Blur * 0.35 * i / (N - 1));
    col += SceneTextureLookup(ViewportUVToSceneTextureUV(s, 14), 14, false).rgb;
}
col /= N;
// ...out to Spread from the caster (0: none, 1: the whole screen): it spreads out as it starts, gathers back as it ends
float r = length(d * float2(1.78, 1.0));
float m = 1.0 - smoothstep(Spread * 2.1 - 0.2, Spread * 2.1, r);
col = lerp(sharp, col, m);
col = lerp(col, 1.0 - saturate(col), Invert);
// while it lasts: darker, less colour
float l = dot(col, float3(0.299, 0.587, 0.114));
col = lerp(col, lerp(col, l.xxx, 0.65) * 0.62, Dim);
// faint white wavy lines drifting across
float w = 0;
for (int k = 0; k < 4; k++)
{
    float y = frac(0.18 + k * 0.27 + Time * 0.015 * (k + 1));
    float wave = y + 0.025 * sin(UV.x * (6.0 + k * 2.0) + Time * (0.6 + 0.2 * k) + k);
    w += smoothstep(0.004, 0.0, abs(UV.y - wave)) * (0.6 + 0.4 * sin(UV.x * 3.0 + Time + k));
}
col += saturate(w) * 0.22 * Waves;
return col;
"""
c.set_editor_property("code", code)
inputs = []
for n in ("UV", "Center", "Invert", "Blur", "Spread", "Dim", "Waves", "Time", "Scene"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    inputs.append(ci)
c.set_editor_property("inputs", inputs)
MEL.connect_material_expressions(uv, "ViewportUV", c, "UV")
MEL.connect_material_expressions(center, "", c, "Center")
for p, n in zip(params, ("Invert", "Blur", "Spread", "Dim", "Waves")):
    MEL.connect_material_expressions(p, "", c, n)
MEL.connect_material_expressions(time, "", c, "Time")
MEL.connect_material_expressions(scene, "Color", c, "Scene")  # (keeps the scene texture in the graph for the lookup)
MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(mat)
eal.save_loaded_asset(mat)
log.write("done\n")
log.close()
