"""The flight vapour's mist: /Game/EFP/Materials/M_EFP_Vapor (the user, 2026-11-27, after a UE5 flight clip - youtube
shorts 75V1zMo5CzM: a white mist streams back from behind the legs when the flight is fast; Perfect glide only).

Translucent and unlit, on the engine's 1 m plane turned to the camera (AEFPPlayer::UpdateFlightVapor): a soft round
puff, thick in the middle and gone at the rim, its edge eaten unevenly so no two look alike (Seed). Drawn after depth
of field, past the anime look's post material, which repaints the frame from the base colours.

Parameters: Color, Brightness, Opacity, Seed, Shade (the rim and underside that much towards dark - reads over the sea).
Also drawn as the hand and foot wisps (11-27 later, in place of the old ribbon).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/FX/make_vapor.py" -unattended -nosplash -nullrhi
Writes Saved/make_vapor.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_Vapor"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_vapor.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
try:
    mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_DOF)
    log.write("after depth of field\n")
except Exception as e:
    log.write("translucency pass not set: %s\n" % e)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(name, value, y):
    n = node(unreal.MaterialExpressionScalarParameter, -900, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


def custom(code, out_type, inputs, y):
    c = node(unreal.MaterialExpressionCustom, -300, y)
    c.set_editor_property("output_type", out_type)
    c.set_editor_property("description", "EFP vapour")
    ins = []
    for name, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    c.set_editor_property("code", code)
    log.write("inputs connected: %s\n" % [MEL.connect_material_expressions(src[0], src[1], c, name) for name, src in inputs])
    return c


color = node(unreal.MaterialExpressionVectorParameter, -900, -300)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

# Shade (11-27 later, the user: "바다에서는 안 보임" - white alone sank into the bright sea): the rim and the underside go
# Shade of the way to dark, so the puff reads by contrast over the sea and by its white core over land
SHADE = """
float2 p = UV * 2.0 - 1.0;
float edge = saturate(1.0 - length(p));
float2 q = p * 1.7 + Seed * 13.1;
float n = 0.5 + 0.25 * sin(q.x * 3.1 + sin(q.y * 2.3 + Seed * 5.0) * 1.7) + 0.25 * sin(q.y * 4.3 + sin(q.x * 1.9 - Seed * 3.0) * 2.1);
float light = saturate(pow(edge, 0.5) * 1.3 - 0.1) * lerp(0.7, 1.0, n) * saturate(0.75 - p.y * 0.35);
return Color * Brightness * lerp(1.0 - Shade, 1.0, light);
"""
uvs = node(unreal.MaterialExpressionTextureCoordinate, -900, -40)
seed = scalar("Seed", 0.0, 240)
glow = custom(SHADE, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
              [("Color", (color, "RGB")), ("Brightness", (scalar("Brightness", 1.0, -120), "")),
               ("Shade", (scalar("Shade", 0.0, -200), "")), ("UV", (uvs, "")), ("Seed", (seed, ""))], -200)

ALPHA = """
float2 p = UV * 2.0 - 1.0;
float edge = saturate(1.0 - length(p));
// an uneven cloud: two warped waves, different for every Seed
float2 q = p * 1.7 + Seed * 13.1;
float n = 0.5 + 0.25 * sin(q.x * 3.1 + sin(q.y * 2.3 + Seed * 5.0) * 1.7) + 0.25 * sin(q.y * 4.3 + sin(q.x * 1.9 - Seed * 3.0) * 2.1);
float a = pow(edge, 1.6) * lerp(0.55, 1.0, n);
a *= smoothstep(0.0, 0.35, edge - (1.0 - n) * 0.25);
return saturate(a * Opacity);
"""
alpha = custom(ALPHA, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
               [("UV", (node(unreal.MaterialExpressionTextureCoordinate, -900, 60), "")),
                ("Opacity", (scalar("Opacity", 0.4, 160), "")), ("Seed", (seed, ""))], 120)

log.write("emissive %s\n" % MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
log.write("opacity %s\n" % MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY))

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
