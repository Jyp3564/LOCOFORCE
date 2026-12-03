"""Work-zone dimming (spec 지역 배경, 2026-11-21): /Game/EFP/Materials/M_EFP_ZoneDim.

A post-process material (after tonemapping) the game mode puts on its readability volume as a dynamic instance. While
the briefing look (관찰) and the scouting screen (정찰) are up, everything outside the stage's painted work zone is laid
a little darker, so what is in play stands apart from the backdrop. The zone is a rectangle on the ground (seen from
above; anything standing over it - the structure, however tall - counts as inside), its edge softened. The sky is left
alone, and so are characters (custom stencil 16 and up: the trooper on the train, EFP::CharacterStencil).

Parameters (the game mode sets them per stage, AEFPGameMode::UpdateZoneDim):
  ZoneCenter (vector, world cm: x, y)    the rectangle's middle
  ZoneAxis   (vector: x, y)              unit world direction of the rectangle's first side (the spec's +x)
  ZoneHalf   (vector, cm: x, y)          half its size along ZoneAxis and square to it
  Amount     (scalar 0..1)               how far it is faded in (0: no effect at all)
  Dim        (scalar 0..1)               how much darker outside at full amount
  Soft       (scalar, cm)                the width of the edge's fade
  Zone2Center, Zone2Half                 a second rectangle, same axis (2026-12-03: the stages on two islands, a zone
                                         each - between them the sea is dimmed); Zone2Half x 0: none

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_zone_dim_material.py" -unattended -nosplash -nullrhi
Writes Saved/make_zone_dim_material.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_ZoneDim"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_zone_dim_material.log", "w")


def enum(cls, *names):
    for n in names:
        if hasattr(cls, n):
            return getattr(cls, n)
    raise RuntimeError("none of %s on %s" % (names, cls))


if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property("blendable_location", enum(unreal.BlendableLocation,
    "BL_SCENE_COLOR_AFTER_TONEMAPPING", "BL_AFTER_TONEMAPPING"))


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scene_tex(ids, x, y):
    n = node(unreal.MaterialExpressionSceneTexture, x, y)
    n.set_editor_property("scene_texture_id", enum(unreal.SceneTextureId, *ids))
    return n


def vector(name, value, x, y):
    n = node(unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(*value))
    return n


def scalar(name, value, x, y):
    n = node(unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


color = scene_tex(("PPI_POST_PROCESS_INPUT0",), -900, -400)
depth = scene_tex(("PPI_SCENE_DEPTH",), -900, -250)
stencil = scene_tex(("PPI_CUSTOM_STENCIL",), -900, -100)
world = node(unreal.MaterialExpressionWorldPosition, -900, 50)
center = vector("ZoneCenter", (0.0, 0.0, 0.0, 0.0), -900, 150)
# (subtracted in the graph, where large world positions keep their precision; the custom code sees small offsets)
offset = node(unreal.MaterialExpressionSubtract, -650, 100)
axis = vector("ZoneAxis", (1.0, 0.0, 0.0, 0.0), -900, 300)
half = vector("ZoneHalf", (1.0e6, 1.0e6, 0.0, 0.0), -900, 450)
center2 = vector("Zone2Center", (0.0, 0.0, 0.0, 0.0), -900, 900)
offset2 = node(unreal.MaterialExpressionSubtract, -650, 900)
half2 = vector("Zone2Half", (0.0, 0.0, 0.0, 0.0), -900, 1050)
amount = scalar("Amount", 0.0, -900, 600)
dim = scalar("Dim", 0.35, -900, 700)
soft = scalar("Soft", 150.0, -900, 800)

CODE = r"""
float3 sc = SceneColor.rgb;
if (Amount <= 0.001) return sc;
if (SceneDepth.r > 2.0e6) return sc;          // the sky (the sea ends 10 km out, the painted sky is at 40 km)
if (round(Stencil.r) >= 15.5) return sc;      // characters (EFP::CharacterStencil and up)
float2 ax = normalize(ZoneAxis.xy + float2(1e-6, 0.0));
float2 ay = float2(-ax.y, ax.x);
float2 l = float2(dot(Offset.xy, ax), dot(Offset.xy, ay));
float2 q = abs(l) - ZoneHalf.xy;
float outside = length(max(q, 0.0));           // ground distance out of the rectangle (0 inside)
if (Zone2Half.x > 0.0)
{
    float2 l2 = float2(dot(Offset2.xy, ax), dot(Offset2.xy, ay));
    outside = min(outside, length(max(abs(l2) - Zone2Half.xy, 0.0)));
}
float m = saturate(outside / max(Soft, 1.0));
m = m * m * (3.0 - 2.0 * m);
return sc * (1.0 - saturate(Dim) * saturate(Amount) * m);
"""
cnode = node(unreal.MaterialExpressionCustom, -400, 0)
cnode.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
cnode.set_editor_property("description", "ZoneDim")
inputs = []
for n in ("SceneColor", "SceneDepth", "Stencil", "Offset", "ZoneAxis", "ZoneHalf", "Amount", "Dim", "Soft", "Offset2", "Zone2Half"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    inputs.append(ci)
cnode.set_editor_property("inputs", inputs)
cnode.set_editor_property("code", CODE)

ok = [
    MEL.connect_material_expressions(world, "", offset, "A"),
    MEL.connect_material_expressions(center, "", offset, "B"),
    MEL.connect_material_expressions(color, "Color", cnode, "SceneColor"),
    MEL.connect_material_expressions(depth, "Color", cnode, "SceneDepth"),
    MEL.connect_material_expressions(stencil, "Color", cnode, "Stencil"),
    MEL.connect_material_expressions(offset, "", cnode, "Offset"),
    MEL.connect_material_expressions(axis, "", cnode, "ZoneAxis"),
    MEL.connect_material_expressions(half, "", cnode, "ZoneHalf"),
    MEL.connect_material_expressions(amount, "", cnode, "Amount"),
    MEL.connect_material_expressions(dim, "", cnode, "Dim"),
    MEL.connect_material_expressions(soft, "", cnode, "Soft"),
    MEL.connect_material_expressions(world, "", offset2, "A"),
    MEL.connect_material_expressions(center2, "", offset2, "B"),
    MEL.connect_material_expressions(offset2, "", cnode, "Offset2"),
    MEL.connect_material_expressions(half2, "", cnode, "Zone2Half"),
    MEL.connect_material_property(cnode, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
]
log.write("connections %s\n" % ok)

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s (exists %s)\n" % (PATH + "/" + NAME, eal.does_asset_exist(PATH + "/" + NAME)))
log.close()
