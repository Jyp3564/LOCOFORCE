"""The kick's 강화 aura round the whole body (the user, 2026-11-27: an anime aura - a band of light hugging the
body, its grain flowing up and its edge wavering, a little; no hair shape, no sparkles; the level's colours). /Game/EFP/Materials/M_EFP_BodyGlow, a
post-process material UEFPWeaponAura drives:

  - what glows: the pixels whose custom-depth stencil carries bit 64 (EFP::GlowStencil - set on the body only while
    its aura is on); the outline is blurred outward over Radius (screen heights, from the body's size and distance),
    stretched Up times as far above it, breathing very slowly (Time);
  - ColorA / ColorB: a 강화 level's colours - Split 0: ColorA close to the body, ColorB further out; Split 1: ColorA at
    the feet to ColorB at the head, turning over SplitBlend of the body's height (Top..Bottom on screen); Intensity scales it. Laid on with a screen blend after tonemapping (after the
    anime look, which repaints everything before it), before the slow-time effect (priority 40 < its 50).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_body_glow.py" -unattended -nosplash -nullrhi
Writes Saved/make_body_glow.log.
"""
import unreal

PATH, NAME = "/Game/EFP/Materials", "M_EFP_BodyGlow"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_body_glow.log", "w")

if eal.does_asset_exist(PATH + "/" + NAME):
    mat = unreal.load_asset(PATH + "/" + NAME)
    MEL.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
mat.set_editor_property("blendable_priority", 40)


def node(cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(name, value, y):
    n = node(unreal.MaterialExpressionScalarParameter, -900, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


def vector(name, value, y):
    n = node(unreal.MaterialExpressionVectorParameter, -900, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


scene = node(unreal.MaterialExpressionSceneTexture, -900, -400)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
sten = node(unreal.MaterialExpressionSceneTexture, -900, -250)
sten.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_CUSTOM_STENCIL)
uv = node(unreal.MaterialExpressionScreenPosition, -900, -100)
time = node(unreal.MaterialExpressionTime, -900, 0)
ins = {"Radius": scalar("Radius", 0.03, 100), "Up": scalar("Up", 1.7, 190), "Intensity": scalar("Intensity", 1.0, 280),
       "Split": scalar("Split", 0.0, 370), "SplitBlend": scalar("SplitBlend", 0.16, 1010), "Top": scalar("Top", 0.2, 1100), "Bottom": scalar("Bottom", 0.8, 1190), "Fill": scalar("Fill", 0.25, 740), "Waver": scalar("Waver", 1.0, 830), "Tint": scalar("Tint", 0.7, 1280), "Edge": scalar("Edge", 0.0, 1370), "SplitAt": scalar("SplitAt", 0.45, 1460), "RiseSpeed": scalar("RiseSpeed", 1.0, 920), "ColorA": vector("ColorA", unreal.LinearColor(1.0, 0.85, 0.45, 1), 460),
       "ColorB": vector("ColorB", unreal.LinearColor(1.0, 0.95, 0.8, 1), 600)}

c = node(unreal.MaterialExpressionCustom, -400, 0)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
c.set_editor_property("description", "BodyGlow")
code = r"""
struct FGlow
{
    float On(float2 p)
    {
        p = clamp(p, 0.001, 0.999);
        uint s = (uint)round(SceneTextureLookup(ViewportUVToSceneTextureUV(p, PPI_CustomStencil), PPI_CustomStencil, false).r);
        return (s & 64u) != 0u ? 1.0 : 0.0;
    }
    float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float Noise(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
    }
    float Fbm(float2 p) { return Noise(p) * 0.55 + Noise(p * 2.03 + 5.1) * 0.3 + Noise(p * 4.1 + 9.7) * 0.15; }
};
FGlow G;
float3 col = SceneTextureLookup(ViewportUVToSceneTextureUV(UV, 14), 14, false).rgb;
float asp = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;   // width / height
float R = Radius;
float self = G.On(UV);
// The anime aura (the user, 2026-11-27: "살짝 위로 올라가며 일렁거리는 느낌" - not just the outline moving): a band of
// light round the body whose bright and dark grain flows upward (noise scrolling up at RiseSpeed, its cells tall and
// narrow) and whose outer edge wavers (the band read off the body through a sideways-wobbling lookup); it reaches Up
// times further above the body and thins out going up, so it breaks into tongues there. Waver (0..1, by 강화 level -
// the user: no wavering at the low levels, from about +5 up) scales all of the movement: 0 is a calm, still band.
float Wv = saturate(Waver);
float t = Time * RiseSpeed;
float2 gp = float2(UV.x * asp / (R * 1.1), UV.y / (R * 2.6));
float warp = G.Noise(gp * 0.7 + float2(0.0, t * 0.6)) - 0.5;
float2 base = UV + float2(warp * Wv * R * 0.55 / asp, 0.0);
float nearS = 0, nearW = 0, farS = 0, farW = 0;
const int DIRS = 16, RINGS = 5;
for (int i = 0; i < DIRS; i++)
{
    float a = (i + 0.5) * 6.2831853 / DIRS;
    float2 d = float2(cos(a) / asp, sin(a));
    // (screen y runs down: a sample below this pixel looks at the body under it - reaching further there lets the
    // band rise above the head and shoulders)
    if (d.y > 0) d.y *= Up;
    for (int j = 1; j <= RINGS; j++)
    {
        float k = (float)j / RINGS;
        float w = exp(-k * k * 2.0);
        float m = G.On(base + d * R * k);
        farS += m * w; farW += w;
        if (j <= 1) { nearS += m * w; nearW += w; }
    }
}
float band = saturate(farS / farW * 2.4);          // 1 at the body, falling to 0 at the band's reach
float rim = saturate(nearS / nearW * 1.6);         // the thin bright edge right at the outline
// the grain flowing up: where the noise is high the band holds out further, where low it breaks
float n = saturate((G.Fbm(gp + float2(warp * 0.8, t)) - 0.25) / 0.55);
float flame = saturate((band * 1.1 - (1.0 - n) * 0.9 * Wv) * (1.0 + 1.2 * Wv));
// bright and dark streaks riding up through it (ridged noise, tall cells) - what makes the flow read
float ridge = 1.0 - abs(2.0 * G.Noise(gp * float2(1.6, 1.0) + float2(1.7, t * 1.3)) - 1.0);
float streak = lerp(1.0, 0.35 + 0.8 * ridge * ridge, Wv);
// gaps the band fills right through (between the legs) dimmer, so it stays a band round the outline, not a sheet
float core = smoothstep(0.92, 1.0, band);
// a level's two colours (the user: both must show on an even level). Split 1: ColorA from the feet to ColorB at the
// head, turning over the middle SplitBlend of the body's height on screen (Top..Bottom, viewport 0..1); Split 0:
// ColorA close to the body, ColorB further out
float h = saturate((Bottom - UV.y) / max(Bottom - Top, 0.001));
float vmix = smoothstep(0.5 - SplitBlend * 0.5, 0.5 + SplitBlend * 0.5, h);
float omix = 1.0 - smoothstep(SplitAt - 0.1, SplitAt + 0.1, band);   // (SplitAt 0.45; lower in flight: the first colour fills more of a thin band)
float3 c = lerp(ColorA.rgb, ColorB.rgb, Split > 0.5 ? vmix : omix);
float3 cin = Split > 0.5 ? c : ColorA.rgb;
float3 glow = c * flame * streak * (1.0 - 0.45 * core) + cin * rim * 0.5;
glow *= Intensity * (1.0 - self);
glow += self * cin * Fill;
// what lies under the aura (outside the body) tinted towards its colour first - a screen blend alone washes it out over
// a bright sky or floor (the +10 yellow went cream there) - then a screen blend: light added without blowing out
float cov = saturate(max(glow.r, max(glow.g, glow.b))) * (1.0 - self);
float3 hue = c / max(max(c.r, max(c.g, c.b)), 0.001);
float3 under = saturate(col) * lerp(float3(1, 1, 1), hue, cov * Tint);   // (Tint 0.7; less in flight, UEFPWeaponAura)
// Edge (in flight; 0 standing - the user, 11-27: "모래서든 어디서든 다 보여야"): a thin dark rim just outside the band, so
// it reads by contrast over bright sand, sea and sky rather than by brightness (which washes out there)
float raw = farS / farW;
float ring = smoothstep(0.0, 0.05, raw) * (1.0 - smoothstep(0.1, 0.25, raw));
ring *= 1.0 - saturate(max(glow.r, max(glow.g, glow.b)) * 2.0);   // (only past the colour: a soft shadow, not black fuzz in it)
under *= 1.0 - Edge * ring * (1.0 - self);
return 1.0 - (1.0 - under) * (1.0 - saturate(glow));
"""
c.set_editor_property("code", code)
inputs = []
for n in ("UV", "Time", "Radius", "Up", "Intensity", "Split", "SplitBlend", "Top", "Bottom", "Fill", "Waver", "RiseSpeed", "Tint", "Edge", "SplitAt", "ColorA", "ColorB", "Scene", "Stencil"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    inputs.append(ci)
c.set_editor_property("inputs", inputs)
MEL.connect_material_expressions(uv, "ViewportUV", c, "UV")
MEL.connect_material_expressions(time, "", c, "Time")
for n, p in ins.items():
    MEL.connect_material_expressions(p, "", c, n)
MEL.connect_material_expressions(scene, "Color", c, "Scene")
MEL.connect_material_expressions(sten, "Color", c, "Stencil")  # (keeps the stencil in the graph for the lookups)
MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(mat)
eal.save_loaded_asset(mat)
log.write("done\n")
log.close()
