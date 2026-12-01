"""Hidden-target silhouettes (the 2026-11-19 readability report, 2-B): /Game/EFP/Materials/M_EFP_HiddenTargets.

A post-process material (after tonemapping) the game mode puts on an unbound volume. Each standing target draws
itself into custom depth with its kind as the stencil (EFPTarget::HiddenStencil: 1 grunt, 2 armoured, 3 exposed,
4 big, 5 weak point; plus 16 on characters for the anime look, so only the low four bits are read here). Where something stands in front of it (the scene is nearer than its custom depth), its shape is
laid over in its kind's colour (EFPTarget::GlowColor) in fine diagonal stripes, breathing a little: low key and always
on - shown only where it is hidden - rather than an x-ray mode to hold. Needs r.CustomDepth=3 (Config/DefaultEngine.ini).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_readability_materials.py" -unattended -nosplash -nullrhi
Writes Saved/make_readability_materials.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_HiddenTargets"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_readability_materials.log", "w")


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


color = scene_tex(("PPI_POST_PROCESS_INPUT0",), -800, -300)
depth = scene_tex(("PPI_SCENE_DEPTH",), -800, -100)
custom = scene_tex(("PPI_CUSTOM_DEPTH",), -800, 100)
stencil = scene_tex(("PPI_CUSTOM_STENCIL",), -800, 300)
time = node(unreal.MaterialExpressionTime, -800, 500)

CODE = r"""
float3 sc = SceneColor.rgb;
float k = fmod(round(Stencil.r), 16.0);   // bit 16 marks a character for the anime look (EFP::CharacterStencil)
if (k < 0.5) return sc;
// Hidden: the nearest thing here is well in front of the target's own surface.
if (CustomDepth.r <= SceneDepth.r + 25.0) return sc;
float3 c = float3(0.2, 1.0, 0.55);          // 1 grunt
if (k > 1.5) c = float3(0.75, 0.88, 1.0);   // 2 armoured
if (k > 2.5) c = float3(1.0, 0.8, 0.15);    // 3 exposed
if (k > 3.5) c = float3(1.0, 0.18, 0.1);    // 4 big
if (k > 4.5) c = float3(1.0, 0.35, 0.15);   // 5 weak point
float2 px = Parameters.SvPosition.xy;
float stripe = frac((px.x + px.y) / 9.0) < 0.5 ? 1.0 : 0.4;
float a = 0.55 * stripe * (0.85 + 0.15 * sin(Time * 5.0));
return lerp(sc, c, a);
"""
cnode = node(unreal.MaterialExpressionCustom, -400, 0)
cnode.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
cnode.set_editor_property("description", "HiddenTargets")
inputs = []
for n in ("SceneColor", "SceneDepth", "CustomDepth", "Stencil", "Time"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    inputs.append(ci)
cnode.set_editor_property("inputs", inputs)
cnode.set_editor_property("code", CODE)

ok = [
    MEL.connect_material_expressions(color, "Color", cnode, "SceneColor"),
    MEL.connect_material_expressions(depth, "Color", cnode, "SceneDepth"),
    MEL.connect_material_expressions(custom, "Color", cnode, "CustomDepth"),
    MEL.connect_material_expressions(stencil, "Color", cnode, "Stencil"),
    MEL.connect_material_expressions(time, "", cnode, "Time"),
    MEL.connect_material_property(cnode, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
]
log.write("connections %s\n" % ok)

MEL.recompile_material(mat)
eal.save_asset(PATH + "/" + NAME)
log.write("saved %s\n" % (PATH + "/" + NAME))
log.close()
