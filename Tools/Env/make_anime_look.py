"""The game's anime look (2026-11-19, the user's reference picture: "이 카툰풍을 제대로 만들어줘", our own shaders; the
Fab toon packs in the project are only references). Three materials in /Game/EFP/Materials/Anime:

M_EFP_AnimePost - post-process, before DOF (so TSR smooths its lines). Per lit pixel:
  * light -> two flat tones: how lit a pixel is = its radiance over what the sun alone would give its albedo
    (exposure taken out with View.OneOverPreExposure, the sun from the atmosphere light), split at LitThreshold into
    the lit colour or the cool shadow colour - shadows, AO and soft falloff all become one clean shade;
  * albedo simplified: a Kuwahara filter over the GBuffer base colour (so metals keep their paint), same-surface samples only, flattens photo
    textures (sand grain, rock noise) into painted patches, then a saturation lift;
  * lines: silhouettes from depth (inverse depth predicted along the surface, so floors and walls draw none), creases
    from normals, and near the camera "drawn" lines where the albedo steps hard (wood grain, cracks, seams);
  * unlit pixels (the sky, the sea, unlit effects) and pixels brighter than the sun could make them (emission,
    glints, additive effects) are left as they are, lines aside.
  Its output is in display terms (white albedo in sun -> LitColor), the same whatever the auto exposure does.
M_EFP_AnimeSky - unlit sky dome: cobalt gradient, bright band at the horizon, crisp cumulus (domain-warped fbm,
  hard edged, white tops and blue-grey undersides from the density toward the zenith) and cirrus streaks.
M_EFP_AnimeOcean - unlit sea: deep azure under the camera to bright cyan at the horizon, white glints out far.
Sky and sea divide by the pre-exposure too, so they show their colours as written.

AEFPToonLook (Source/FAproject/Game/EFPToonLook.cpp) puts them on and sets the volume (no film tone curve, no AO,
no vignette). Run with the editor closed:

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/make_anime_look.py" -unattended -nosplash -nullrhi
Writes Saved/make_anime_look.log.
"""
import os
import unreal

PATH = "/Game/EFP/Materials/Anime"
MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "make_anime_look.log", "w")


def enum(cls, *names):
    for n in names:
        if hasattr(cls, n):
            return getattr(cls, n)
    raise RuntimeError("none of %s on %s" % (names, cls))


def fresh(name):
    if eal.does_asset_exist(PATH + "/" + name):
        mat = unreal.load_asset(PATH + "/" + name)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())
    return mat


class Graph:
    def __init__(self, mat):
        self.mat, self.y = mat, -1200

    def node(self, cls, x=-900):
        self.y += 110
        return MEL.create_material_expression(self.mat, cls, x, self.y)

    def scene_tex(self, *ids):
        n = self.node(unreal.MaterialExpressionSceneTexture)
        n.set_editor_property("scene_texture_id", enum(unreal.SceneTextureId, *ids))
        return n, "Color"

    def scalar(self, name, value, group):
        n = self.node(unreal.MaterialExpressionScalarParameter)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", value)
        n.set_editor_property("group", group)
        return n, ""

    def vector(self, name, rgb, group):
        n = self.node(unreal.MaterialExpressionVectorParameter)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        n.set_editor_property("group", group)
        return n, ""

    def custom(self, desc, code, out_type, inputs):
        c = MEL.create_material_expression(self.mat, unreal.MaterialExpressionCustom, -300, 0)
        c.set_editor_property("output_type", out_type)
        c.set_editor_property("description", desc)
        ins = []
        for name, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", name)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        c.set_editor_property("code", code)
        ok = [MEL.connect_material_expressions(src[0], src[1], c, name) for name, src in inputs]
        log.write("%s inputs connected: %s\n" % (desc, ok))
        return c

    def finish(self, c, prop):
        log.write("output %s\n" % MEL.connect_material_property(c, "", prop))
        MEL.recompile_material(self.mat)
        eal.save_asset(self.mat.get_path_name().split(".")[0])
        log.write("saved %s\n" % self.mat.get_path_name())


NOISE = r"""
    // (hashes that scale the input down first: they stay random at the large coordinates of the high octaves, where
    // multiplying up first lost precision and drew straight-edged shards)
    float Hash(float2 p)
    {
        float3 q = frac(p.xyx * 0.1031);
        q += dot(q, q.yzx + 33.33);
        return frac((q.x + q.y) * q.z);
    }
    float Noise(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        float2 u = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), u.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), u.x), u.y);
    }
    float Fbm(float2 p, int Oct)
    {
        // each octave turned (~37 deg) as well as doubled, so the value-noise grid never lines up into squares
        float s = 0.0, a = 0.5;
        for (int i = 0; i < Oct; i++) { s += a * Noise(p); p = mul(float2x2(1.6, 1.2, -1.2, 1.6), p) + float2(17.1, 9.2); a *= 0.5; }
        return s;
    }
"""

WORLEY = r"""
    float2 Hash2(float2 p)
    {
        float3 q = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
        q += dot(q, q.yzx + 33.33);
        return frac((q.xx + q.yz) * q.zy);
    }
    // distance to the nearest of one random point per cell
    float Worley(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        float m = 1.0;
        for (int y = -1; y <= 1; y++)
            for (int x = -1; x <= 1; x++)
            {
                float2 o = float2(x, y);
                float2 r = o + Hash2(i + o) - f;
                m = min(m, dot(r, r));
            }
        return sqrt(m);
    }
    // round bumps on bumps: the cauliflower edge of a cumulus
    float Puffs(float2 p)
    {
        float s = 0.0, a = 0.5;
        for (int i = 0; i < 4; i++) { s += a * (1.0 - Worley(p)); p = mul(float2x2(1.6, 1.2, -1.2, 1.6), p) + float2(5.3, 1.7); a *= 0.5; }
        return s;
    }
"""

# ---------------------------------------------------------------- post-process
POST = r"""
struct FAnimeLook
{
    float Lum(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
    float InvDepth(float2 uv) { return 1.0 / max(SceneTextureLookup(uv, 1, false).r, 1e-3); }
    // a playable character (stencil bit 32, EFP::PlayerStencil) seen at uv, not something behind it
    float Player(float2 uv)
    {
        uint s = (uint)round(SceneTextureLookup(uv, PPI_CustomStencil, false).r);
        float d = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
        return ((s & 32u) != 0u && abs(SceneTextureLookup(uv, PPI_CustomDepth, false).r - d) < max(d * 0.01, 3.0)) ? 1.0 : 0.0;
    }
};
FAnimeLook A;

float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float2 tx = View.BufferSizeAndInvSize.zw;
float px = max(ViewSz.y, 1.0) / 1080.0;
float3 sc = SceneColor.rgb;
// (a NaN or infinity in the scene colour would ride the temporal history and spread: never pass one on)
if (!(dot(sc, 1.0) >= 0.0 && dot(sc, 1.0) < 1.0e7)) sc = 0.0;
float dC = Depth.r;
if (round(SMID.r) < 0.5) return sc;   // the sky, the sea, unlit effects: as they are

// a character (custom-depth stencil bit 16, EFP::CharacterStencil) and it is what we see here, not behind it
uint st = (uint)round(Stencil.r);
float ch = ((st & 16u) != 0u && abs(CustomDepth.r - dC) < max(dC * 0.01, 3.0)) ? 1.0 : 0.0;
float outS = min(View.OneOverPreExposure, 256.0);
float sunL = max(A.Lum(View.AtmosphereLightIlluminanceOnGroundPostTransmittance[0].rgb), SunFloor);
// The playable characters (bit 32 on top, EFP::PlayerStencil; the user, 2026-11-24: their faces were made to be
// seen and the look hid them): none of the look - no bands, no flattening, no lines, no rim - only a filmic curve,
// since this volume turns the engine's off: white in full sun lands at PlayerExposure before it.
if ((st & 32u) != 0u && ch > 0.5)
{
    float3 x = max(sc, 0.0) * (PI / sunL) * PlayerExposure;
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)) * outS;
}

// ---- lines ----
float W = max(LineWidth * px * lerp(1.0, CharLineScale, ch), 1.0);
float iC = 1.0 / max(dC, 1e-3);
float iL = A.InvDepth(uv - float2(tx.x, 0)), iR = A.InvDepth(uv + float2(tx.x, 0));
float iU = A.InvDepth(uv - float2(0, tx.y)), iD = A.InvDepth(uv + float2(0, tx.y));
// inverse depth runs straight across a flat surface on screen: predict each sample from the flatter side
float gx = abs(iC - iL) < abs(iR - iC) ? iC - iL : iR - iC;
float gy = abs(iC - iU) < abs(iD - iC) ? iC - iU : iD - iC;
float3 nC = normalize(Nrm.xyz);
float cosC = cos(radians(CreaseAngle));
float sil = 0.0, crease = 0.0;
for (int k = 0; k < 8; k++)
{
    float a = k * 0.7853982 + ((k & 1) ? 0.0 : 0.3926991);
    float2 o = float2(cos(a), sin(a)) * W;
    float iS = A.InvDepth(uv + o * tx);
    float iP = iC + gx * o.x + gy * o.y;
    if (iS < iP * (1.0 - DepthThreshold)) sil = 1.0;           // the sample lies well behind: our edge
    else if (iS <= iP * (1.0 + DepthThreshold))
    {
        float3 nS = normalize(SceneTextureLookup(uv + o * 0.6 * tx, 8, false).xyz);
        if (dot(nC, nS) < cosC) crease = 1.0;
    }
}
float h = 0.75 * W;
float gT = abs(sqrt(A.Lum(SceneTextureLookup(uv + float2(h * tx.x, 0), 5, false).rgb)) - sqrt(A.Lum(SceneTextureLookup(uv - float2(h * tx.x, 0), 5, false).rgb)))
         + abs(sqrt(A.Lum(SceneTextureLookup(uv + float2(0, h * tx.y), 5, false).rgb)) - sqrt(A.Lum(SceneTextureLookup(uv - float2(0, h * tx.y), 5, false).rgb)));
float texLine = smoothstep(TexLineThreshold, TexLineThreshold * 1.6, gT) * lerp(TexLines, CharTexLines, ch) * (1.0 - smoothstep(TexLineNear, TexLineNear * 2.5, dC));
// (no line drawn round a playable character from the scenery's side either: none of its samples on one)
if (texLine > 0.0 && dC < TexLineNear * 2.5)
    if (A.Player(uv + float2(h * tx.x, 0)) + A.Player(uv - float2(h * tx.x, 0)) + A.Player(uv + float2(0, h * tx.y)) + A.Player(uv - float2(0, h * tx.y)) > 0.0)
        texLine = 0.0;
float lineA = max(max(sil, crease * CreaseOpacity), texLine) * (1.0 - 0.6 * smoothstep(LineFadeStart, LineFadeStart * 3.0, dC));

// ---- how lit: radiance over what the sun alone gives this albedo ----
float albL = max(A.Lum(Base.rgb), 0.03);
// (before-tonemap post-process inputs come in as absolute radiance: PostProcessInput0 is divided by the
// pre-exposure for us, MaterialTemplate.ush, and our output is multiplied by it, PostProcessMaterialShaders.usf)
float r = A.Lum(sc) / (albL * sunL / PI);
// What is written here is shown times the exposure: every colour this builds is divided by it first, as the sky
// and sea do, so it shows as written whatever the auto exposure does (outS, above).
if (DebugView > 0.5 && DebugView < 1.5) return (r * 0.5).xxx * outS;
if (DebugView > 2.5 && DebugView < 3.5) return lineA.xxx * outS;
if (DebugView > 3.5 && DebugView < 4.5) return Base.rgb * outS;
if (DebugView > 4.5) return float3(0.86, 0.82, 0.73) * outS;
float3 ink = LineColor.rgb;
if (r > PassThrough) return lerp(sc, ink * outS, lineA);   // emission, glints, effects on top

// ---- albedo, simplified: Kuwahara over same-surface samples ----
int R = (int)clamp(round(KuwaharaRadius * px * lerp(1.0, CharKuwahara, ch)), 1.0, 6.0);
float full = (R + 1) * (R + 1);
float3 best = Base.rgb;
float bestV = 1e9;
for (int q = 0; q < 4; q++)
{
    float2 sg = float2((q & 1) ? 1.0 : -1.0, (q & 2) ? 1.0 : -1.0);
    float3 s1 = 0, s2 = 0;
    float n = 0;
    for (int j = 0; j <= R; j++)
        for (int i = 0; i <= R; i++)
        {
            float2 suv = uv + sg * float2(i, j) * KuwaharaStride * tx;
            if (abs(SceneTextureLookup(suv, 1, false).r - dC) > dC * 0.04) continue;
            float3 c = SceneTextureLookup(suv, 5, false).rgb;
            s1 += c; s2 += c * c; n += 1.0;
        }
    if (n < 1.0) continue;
    float3 m = s1 / n;
    float v = dot(max(s2 / n - m * m, 0.0), 1.0) + (n < full * 0.5 ? 0.02 : 0.0);
    if (v < bestV) { bestV = v; best = m; }
}
// flatten what is left of the texture: pull toward the mean of a wide ring of samples on the same surface and of
// a similar colour (so a painted band or stripe keeps its edge; only grain and blotches level out)
float3 ring = 0;
float rn = 0;
float FR = FlattenRadius * px;
for (int f = 0; f < 12; f++)
{
    float a = f * 0.5235988;
    float2 suv = uv + float2(cos(a), sin(a)) * FR * ((f & 1) ? 1.0 : 0.55) * tx;
    if (abs(SceneTextureLookup(suv, 1, false).r - dC) > dC * 0.05) continue;
    float3 c = SceneTextureLookup(suv, 5, false).rgb;
    float3 dc = sqrt(max(c, 0.0)) - sqrt(max(best, 0.0));
    float wgt = exp(-dot(dc, dc) / (FlattenSimilarity * FlattenSimilarity));
    ring += c * wgt;
    rn += wgt;
}
// (dark wood and stone keep more of their grain: in a painting it shows as lighter strokes on the dark, where on a
// bright surface the same texture would read as noise)
float dark = 1.0 - smoothstep(0.03, 0.15, A.Lum(best));
float keep = lerp(lerp(DetailKeep, DarkDetailKeep, dark), CharDetailKeep, ch);
if (rn > 1.0) best = lerp(ring / rn, best, keep);
// ...and get the grain the Kuwahara pass smoothed away back, a little stronger than the photo had it (the reference's
// dark posts show their grain as strokes); near the camera only, where it is drawn rather than shimmering
best = max(best + (Base.rgb - best) * DarkGrain * dark * (1.0 - ch) * (1.0 - smoothstep(TexLineNear, TexLineNear * 2.0, dC)), 0.0);
// painted colour: lighter mid tones, saturation lifted where there is colour (greys stay clean)
best = pow(max(best, 0.0), AlbedoGamma);
float la = A.Lum(best);
float chroma = max(best.r, max(best.g, best.b)) - min(best.r, min(best.g, best.b));
float3 alb = max(lerp(la.xxx, best, 1.0 + (Saturation - 1.0) * smoothstep(0.04, 0.2, chroma)), 0.0);
// Foliage (the pack's palms and bushes are a dark yellow olive, (0.085, 0.089, 0.008)) is painted a light sage green, as
// the reference's palms (lit (196,207,164), shade (123,143,117)); the texture's light and dark stay as a factor.
// Yellow-green albedos only: the tape, sand, rope, wood and rock all have red over green, and a green paint (a
// container, a sign) has far more green than red and keeps its colour.
float gr = best.g / max(best.r, 1e-4);
float fol = smoothstep(0.9, 1.0, gr) * (1.0 - smoothstep(1.4, 1.8, gr)) * smoothstep(1.5, 3.0, best.g / max(best.b, 1e-4))
          * smoothstep(0.02, 0.05, chroma) * (1.0 - ch);
alb = lerp(alb, FoliageColor.rgb * clamp(A.Lum(best) / FoliageRef, 0.5, 1.4), fol * FoliageAmount);

if (DebugView > 1.5 && DebugView < 2.5) return alb * outS;
float thr = lerp(LitThreshold, CharLitThreshold, ch);
float lit = smoothstep(thr - BandSoftness, thr + BandSoftness, r);
// A strong colour keeps its hue in the shade, as a painter keeps it (the reference's tape stays gold in shadow): the
// blue shade over the golden tape came out khaki, (190,169,106).
float chA = max(alb.r, max(alb.g, alb.b)) - min(alb.r, min(alb.g, alb.b));
float3 shadeC = lerp(ShadowColor.rgb, (A.Lum(ShadowColor.rgb) * SatShadowValue).xxx, smoothstep(0.25, 0.6, chA));
float3 col = alb * lerp(lerp(shadeC, CharShadowColor.rgb, ch), LitColor.rgb, lit);
// the sky's blue in the shade, added rather than multiplied: dark wood and stone in shadow go navy instead of grey
col += ShadowLift.rgb * (1.0 - lit) * (1.0 - ch);
// characters: a thin bright rim where the body turns away from us on the side the sun comes from
float3 L = normalize(View.AtmosphereLightDirection[0].xyz);
float fres = 1.0 - saturate(dot(nC, normalize(CamV.xyz)));
float rim = ch * CharRim * smoothstep(CharRimEdge, CharRimEdge + 0.06, fres) * smoothstep(-0.1, 0.25, dot(nC, L));
col = lerp(col, alb * LitColor.rgb * 1.35 + 0.06, saturate(rim));
col = lerp(col, ink + alb * lerp(LineTint, CharLineTint, ch), lineA);
return col * outS;
"""

mat = fresh("M_EFP_AnimePost")
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property("blendable_location", enum(unreal.BlendableLocation, "BL_SCENE_COLOR_BEFORE_DOF", "BL_BEFORE_DOF"))
g = Graph(mat)
view_size = g.node(unreal.MaterialExpressionViewSize)
c = g.custom("EFP anime look", POST, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
    ("SceneColor", g.scene_tex("PPI_POST_PROCESS_INPUT0")),
    ("Base", g.scene_tex("PPI_BASE_COLOR")),
    ("Nrm", g.scene_tex("PPI_WORLD_NORMAL")),
    ("Depth", g.scene_tex("PPI_SCENE_DEPTH")),
    ("SMID", g.scene_tex("PPI_SHADING_MODEL_ID")),
    ("CustomDepth", g.scene_tex("PPI_CUSTOM_DEPTH")),
    ("Stencil", g.scene_tex("PPI_CUSTOM_STENCIL")),
    ("CamV", (g.node(unreal.MaterialExpressionCameraVectorWS), "")),
    ("ViewSz", (view_size, "")),
    # sun-lit faces come out near 1, cast shadows near 0.27 under our bright sky: split well between them
    ("LitThreshold", g.scalar("LitThreshold", 0.5, "Light")),
    ("BandSoftness", g.scalar("BandSoftness", 0.035, "Light")),
    # (2026-11-19 second reference, the low shot under 1-1's slab, measured: lit colours sit at their albedo, not above
    # it - the sand (251,230,211), the tape (224,179,88) - and the shade is a clear sky blue, dark wood (44,46,65))
    ("LitColor", g.vector("LitColor", (1.06, 1.02, 0.97), "Light")),
    # a light, cool shade: half-dark shadows read as night, the reference's are pale blue-grey (as light as the
    # (0.62, 0.69, 0.86) the user kept - a darker one was "과한" - only bluer)
    ("ShadowColor", g.vector("ShadowColor", (0.56, 0.67, 0.98), "Light")),
    ("ShadowLift", g.vector("ShadowLift", (0.006, 0.009, 0.028), "Light")),
    ("SatShadowValue", g.scalar("SatShadowValue", 1.12, "Light")),
    ("SunFloor", g.scalar("SunFloor", 1.0, "Light")),
    # (grazing sheen on sand reaches ~2: only emission and effects go past this)
    ("PassThrough", g.scalar("PassThrough", 3.0, "Light")),
    ("Saturation", g.scalar("Saturation", 1.1, "Albedo")),
    ("KuwaharaRadius", g.scalar("KuwaharaRadius", 3.0, "Albedo")),
    ("KuwaharaStride", g.scalar("KuwaharaStride", 2.0, "Albedo")),
    ("FlattenRadius", g.scalar("FlattenRadius", 18.0, "Albedo")),
    ("DetailKeep", g.scalar("DetailKeep", 0.35, "Albedo")),
    ("DarkDetailKeep", g.scalar("DarkDetailKeep", 0.85, "Albedo")),
    ("DarkGrain", g.scalar("DarkGrain", 1.6, "Albedo")),
    ("FlattenSimilarity", g.scalar("FlattenSimilarity", 0.12, "Albedo")),
    # (0.75 lifted the dark wood to a flat grey; the reference keeps its darks dark)
    ("AlbedoGamma", g.scalar("AlbedoGamma", 0.9, "Albedo")),
    ("FoliageColor", g.vector("FoliageColor", (0.48, 0.6, 0.32), "Albedo")),
    ("FoliageRef", g.scalar("FoliageRef", 0.11, "Albedo")),   # (the palms' mean luminance after AlbedoGamma)
    ("FoliageAmount", g.scalar("FoliageAmount", 1.0, "Albedo")),
    ("LineWidth", g.scalar("LineWidth", 1.6, "Lines")),
    ("DepthThreshold", g.scalar("DepthThreshold", 0.06, "Lines")),
    ("CreaseAngle", g.scalar("CreaseAngle", 50.0, "Lines")),
    ("CreaseOpacity", g.scalar("CreaseOpacity", 0.85, "Lines")),
    ("TexLines", g.scalar("TexLines", 0.8, "Lines")),
    ("TexLineThreshold", g.scalar("TexLineThreshold", 0.12, "Lines")),
    ("TexLineNear", g.scalar("TexLineNear", 3000.0, "Lines")),
    ("LineFadeStart", g.scalar("LineFadeStart", 8000.0, "Lines")),
    ("LineColor", g.vector("LineColor", (0.014, 0.016, 0.035), "Lines")),
    ("LineTint", g.scalar("LineTint", 0.12, "Lines")),
    # characters (the trooper, standing villains): drawn bolder and cleaner than the scenery, shadows warm, a rim
    ("CharLineScale", g.scalar("CharLineScale", 1.6, "Character")),
    ("CharTexLines", g.scalar("CharTexLines", 0.25, "Character")),
    ("CharKuwahara", g.scalar("CharKuwahara", 1.4, "Character")),
    ("CharDetailKeep", g.scalar("CharDetailKeep", 0.2, "Character")),
    ("CharLitThreshold", g.scalar("CharLitThreshold", 0.45, "Character")),
    ("CharShadowColor", g.vector("CharShadowColor", (0.8, 0.7, 0.78), "Character")),
    ("CharRim", g.scalar("CharRim", 0.8, "Character")),
    ("CharRimEdge", g.scalar("CharRimEdge", 0.72, "Character")),
    ("CharLineTint", g.scalar("CharLineTint", 0.2, "Character")),
    # the playable characters: left out of the look, only a filmic curve (white in full sun -> this, then the curve)
    ("PlayerExposure", g.scalar("PlayerExposure", 1.2, "Character")),  # (1.0 sat a little darker than the look turned off)
    # (EFP_ANIME_DEBUG=n in the environment builds the material showing that view: 1 ratio, 2 albedo, 3 lines, 4 base)
    ("DebugView", g.scalar("DebugView", float(os.environ.get("EFP_ANIME_DEBUG", "0")), "Debug")),
])
g.finish(c, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# ---------------------------------------------------------------- sky
SKY = "struct FSky\n{\n" + NOISE + WORLEY + r"""
    // (value-noise fbm sits at 0.5 +- 0.1: Wide() opens it out to about 0.5 +- 0.3)
    float Wide(float v, float k) { return saturate((v - 0.5) * k + 0.5); }
    // Cumulus: big warped masses (fbm) whose edges are made of round puffs (Worley), so the outline reads as a
    // painted cumulus rather than a smear. The masses are small enough that every view of the sky holds several.
    // (a strong warp, 0.5, tore the rims into long smeared tongues; the reference's masses are compact, all puffs)
    float Cloud(float2 p, float PuffAmt, float Warp, float PuffSc, float Solid)
    {
        float2 w = float2(Fbm(p * 0.5 + 3.1, 3), Fbm(p * 0.5 + 7.7, 3)) - 0.5;
        float shape = Wide(Fbm(p * 0.6 + Warp * w + 11.0, 4), Solid);
        // The puffs work mostly the rim of a mass. A steep (Solid) mass is whole inside and empty outside, so they can
        // keep some weight there too: they bump the outline (round, cauliflower) rather than only nudge it, and still
        // cannot punch a hole inside or float a blob far out. (A rim-only weight on a steep mass drew smooth, liquid
        // outlines; strong puffs on a soft one broke the masses into popcorn.)
        return shape + (Puffs(p * PuffSc + 0.6 * w) - 0.5) * PuffAmt * (1.0 - 0.6 * abs(2.0 * shape - 1.0));
    }
};
FSky S;
float3 d = -normalize(V);
float e = d.z;
// The gradient is mixed in display (gamma) space along 1 - (1 - e)^k: the second reference's sky, measured from 52
// degrees up to the horizon, is the same azure overhead and then pales steadily all the way down to an almost white
// cyan, where a mix in linear light along e^k held the deep blue down to a few degrees above the sea.
float f = 1.0 - pow(1.0 - saturate(e), GradientPower);
float3 sky = pow(lerp(pow(HorizonColor.rgb, 1.0 / 2.2), pow(ZenithColor.rgb, 1.0 / 2.2), f), 2.2);
sky = lerp(sky, HorizonGlow.rgb, (1.0 - smoothstep(0.0, GlowHeight, abs(e))) * 0.5);
float2 rad = normalize(d.xy + 1e-5);
// stereographic from the zenith: angle-true, so a puff stays round from overhead down to the horizon (where it is
// half the size) - a painted sky, not a flat cloud layer squashed into streaks by perspective
float2 p = d.xy / (1.0 + max(e, 0.0)) * CloudScale + float2(3.7, 1.3) + Time * Wind;
// a few less clouds high overhead
float c0 = S.Cloud(p, PuffAmount, CloudWarp, PuffScale, CloudSolid) * (1.0 - 0.15 * smoothstep(0.35, 0.9, e));
float mask = smoothstep(Coverage, Coverage + EdgeSoft, c0) * smoothstep(-0.01, 0.05, e);
// the density toward the zenith (up on the screen): cloud above this point -> it is on the underside, in shade
float cUp = S.Cloud(p - rad * ShadeOffset, PuffAmount, CloudWarp, PuffScale, CloudSolid) * (1.0 - 0.15 * smoothstep(0.35, 0.9, e));
float shade = smoothstep(0.0, 0.008, cUp - c0 - ShadeBias);   // a hard-edged shade, as painted
// and the same at puff size: the lower edge of each bump inside the cloud takes a lighter shade
float cUp2 = S.Cloud(p - rad * ShadeOffset * 0.3, PuffAmount, CloudWarp, PuffScale, CloudSolid) * (1.0 - 0.15 * smoothstep(0.35, 0.9, e));
shade = max(shade, 0.55 * smoothstep(0.0, 0.008, cUp2 - c0 - 0.015));
// flecks: small puffs broken off round the rims of the masses (the reference's cumulus shed bits all along their edges)
float fl = S.Puffs(p * FleckScale + float2(7.3, 2.9));
float fleck = smoothstep(FleckThreshold, FleckThreshold + 0.015, fl) * smoothstep(Coverage - FleckReach, Coverage - 0.02, c0)
            * (1.0 - mask) * smoothstep(0.03, 0.1, e);
float3 cloud = lerp(CloudLit.rgb, CloudShade.rgb, max(shade * mask, 0.3 * fleck));
// low clouds fade a little into the pale horizon, as far ones do in the painting
cloud = lerp(cloud, HorizonGlow.rgb, (1.0 - smoothstep(0.0, 0.2, e)) * CloudHaze);
float3 col = lerp(sky, cloud, max(mask, fleck));
// cirrus: thin wisps combed one way, broken up by a warp, high in the sky only
float ang = 0.6;
float2 cp = float2(cos(ang) * p.x - sin(ang) * p.y, sin(ang) * p.x + cos(ang) * p.y) * CirrusScale;
cp += 0.9 * float2(S.Fbm(cp * 0.7 + 4.0, 3), S.Fbm(cp * 0.7 + 9.0, 3));
float ci = S.Wide(S.Fbm(cp * float2(0.5, CirrusStretch) + 21.0, 5), 3.0) * smoothstep(0.42, 0.58, S.Fbm(cp * 0.6 + 31.0, 3));
float cir = smoothstep(CirrusThreshold, CirrusThreshold + CirrusSoft, ci) * smoothstep(0.25, 0.55, e) * CirrusAmount * (1.0 - max(mask, fleck));
col = lerp(col, CloudLit.rgb, cir);
// Seen by the camera: shown as written (divided by the exposure). Seen by the sky light's real-time capture: a fixed
// absolute radiance instead (the capture's own pre-exposure made the painting blaze there, the ambient swamped the
// sun and the cel split wandered over the island in blotches).
if (ResolvedView.RealTimeReflectionCapture > 0.0) return col * CaptureRadiance;
return col * Brightness * min(View.OneOverPreExposure, 256.0);
"""

mat = fresh("M_EFP_AnimeSky")
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
mat.set_editor_property("is_sky", True)
g = Graph(mat)
c = g.custom("EFP anime sky", SKY, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
    ("V", (g.node(unreal.MaterialExpressionCameraVectorWS), "")),
    ("Time", (g.node(unreal.MaterialExpressionTime), "")),
    # (the second reference, sRGB: 52 deg (59,124,219), 35 (83,151,238), 19 (122,186,251), 8 (161,210,251), 3 (178,221,252))
    ("ZenithColor", g.vector("ZenithColor", (0.017, 0.154, 0.68), "Sky")),
    ("HorizonColor", g.vector("HorizonColor", (0.49, 0.77, 0.98), "Sky")),
    ("HorizonGlow", g.vector("HorizonGlow", (0.62, 0.83, 0.97), "Sky")),
    ("GradientPower", g.scalar("GradientPower", 1.8, "Sky")),
    ("GlowHeight", g.scalar("GlowHeight", 0.05, "Sky")),
    ("Brightness", g.scalar("Brightness", 1.0, "Sky")),
    ("CaptureRadiance", g.scalar("CaptureRadiance", 1.0, "Sky")),
    # (2.6 drew one mass over half the sky; the reference holds five or six smaller clusters in a view)
    ("CloudScale", g.scalar("CloudScale", 4.8, "Clouds")),
    ("Coverage", g.scalar("Coverage", 0.75, "Clouds")),
    ("PuffAmount", g.scalar("PuffAmount", 1.6, "Clouds")),
    ("PuffScale", g.scalar("PuffScale", 3.0, "Clouds")),
    ("CloudWarp", g.scalar("CloudWarp", 0.25, "Clouds")),
    # (how solid a mass is: a steeper rim leaves the puffs less to bite, so they bump the outline instead of breaking it
    # into popcorn)
    ("CloudSolid", g.scalar("CloudSolid", 4.5, "Clouds")),
    ("EdgeSoft", g.scalar("EdgeSoft", 0.012, "Clouds")),
    ("ShadeOffset", g.scalar("ShadeOffset", 0.35, "Clouds")),
    ("ShadeBias", g.scalar("ShadeBias", 0.0, "Clouds")),
    ("Wind", g.scalar("Wind", 0.004, "Clouds")),
    # (the reference's lit cloud is a faintly blue white, (237,240,253); its shade a periwinkle)
    ("CloudLit", g.vector("CloudLit", (0.86, 0.89, 0.98), "Clouds")),
    ("CloudShade", g.vector("CloudShade", (0.5, 0.62, 0.9), "Clouds")),
    ("CloudHaze", g.scalar("CloudHaze", 0.35, "Clouds")),
    ("FleckScale", g.scalar("FleckScale", 3.2, "Clouds")),
    ("FleckThreshold", g.scalar("FleckThreshold", 0.66, "Clouds")),
    ("FleckReach", g.scalar("FleckReach", 0.22, "Clouds")),
    ("CirrusAmount", g.scalar("CirrusAmount", 0.35, "Clouds")),
    ("CirrusScale", g.scalar("CirrusScale", 1.6, "Clouds")),
    ("CirrusStretch", g.scalar("CirrusStretch", 7.0, "Clouds")),
    ("CirrusThreshold", g.scalar("CirrusThreshold", 0.72, "Clouds")),
    ("CirrusSoft", g.scalar("CirrusSoft", 0.04, "Clouds")),
])
g.finish(c, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# ---------------------------------------------------------------- sea
SEA = "struct FSea\n{\n" + NOISE + r"""
    // Water depth (m) over an island's sand: AEFPStage::IslandHeightM written again (flat FlatM round its centre, then
    // the beach 1 in 5 / beach scale past a coast that wobbles with CoastStretch, turned by phase), under the sea top at
    // spec y -2. Spec x / z are Unreal y / x (EFP::ToUE). (2026-12-03: flat, beach and phase per island - the big
    // one is 30, 1, 0 - for the stages on two middle-sized islands.)
    float Depth(float2 wp, float2 c, float flat, float beach, float phase, out float th)
    {
        float sx = (wp.y - c.y) / 100.0, sz = (wp.x - c.x) / 100.0;
        float r = sqrt(sx * sx + sz * sz);
        th = atan2(sz, sx + 1e-4);   // (atan2(0, 0) is undefined on some GPUs)
        float tp = th + phase;
        float stretch = 1.0 + 0.35 * sin(3.0 * tp + 0.7) + 0.2 * sin(5.0 * tp + 2.1);
        float d = max(r - flat, 0.0) / (max(beach, 0.05) * stretch);
        float hgt = d < 5.0 ? -0.02 * d * d : -0.5 - 0.2 * (d - 5.0);
        return -2.0 - max(hgt, -7.5);
    }
};
FSea S;
float3 v = normalize(V);
float graz = 1.0 - saturate(v.z);
float t = Time;
float3 col = lerp(NearColor.rgb, FarColor.rgb, pow(graz, FarPower));

// open water: short pale dashes combed one way by the wind, scattered, mostly out in the middle distance (close
// under the camera they would read as a pool's caustics)
float2 q = WP.xy / WaveSize;
float dash = S.Noise(q * float2(0.8, 4.0) + float2(0.05 * t, 0.0));
float strokes = smoothstep(0.8, 0.84, dash) * smoothstep(0.5, 0.7, S.Noise(q * 0.31 + 5.0)) * WaveStrokes;
col = lerp(col, StrokeColor.rgb, strokes * smoothstep(0.35, 0.7, graz) * (1.0 - smoothstep(0.92, 0.99, graz)));

// glints out toward the horizon
float2 p = WP.xy / GlintSize;
float tg = t * GlintSpeed;
float n = S.Noise(p + float2(tg, 0.37 * tg)) * 0.65 + S.Noise(p * 2.7 - float2(0.5 * tg, tg)) * 0.35;
float glint = smoothstep(GlintThreshold, GlintThreshold + 0.02, n) * smoothstep(0.8, 0.985, graz) * GlintAmount;
col = lerp(col, GlintColor.rgb, glint);

// the shore: turquoise over the sand, a white wash at the waterline that comes and goes, and a thin second line
// where the next wave rolls in
if (IslandOn > 0.5)
{
    float th;
    float dep = S.Depth(WP.xy, IslandCenter.xy, IslandFlat, IslandBeach, IslandPhase, th);
    if (Island2On > 0.5)
    {
        float th2;
        float dep2 = S.Depth(WP.xy, Island2Center.xy, Island2Flat, Island2Beach, Island2Phase, th2);
        if (dep2 < dep) { dep = dep2; th = th2; }
    }
    float fn = S.Noise(WP.xy / 120.0 + float2(0.2 * t, 0.0)) - 0.5;
    col = lerp(col, ShallowColor.rgb, (1.0 - smoothstep(0.0, ShallowDepth, dep)) * 0.9);
    float swash = 0.5 + 0.5 * sin(t * FoamSpeed + th * 9.0 + fn * 3.0);
    float edge = FoamDepth * (0.55 + 0.7 * swash);
    float foam = 1.0 - smoothstep(edge * 0.75, edge, dep + fn * 0.06);
    float roll = FoamDepth * 2.8 + 0.25 * sin(t * FoamSpeed * 0.6 + th * 5.0);
    float line2 = (1.0 - smoothstep(0.025, 0.05, abs(dep - roll) + fn * 0.04)) * 0.85;
    col = lerp(col, FoamColor.rgb, saturate(max(foam, line2)));
}
return col * min(View.OneOverPreExposure, 256.0);
"""

mat = fresh("M_EFP_AnimeOcean")
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
g = Graph(mat)
c = g.custom("EFP anime sea", SEA, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
    ("V", (g.node(unreal.MaterialExpressionCameraVectorWS), "")),
    ("WP", (g.node(unreal.MaterialExpressionWorldPosition), "")),
    ("Time", (g.node(unreal.MaterialExpressionTime), "")),
    # (the second reference's open sea at a low angle is a light azure, (117,192,251), lighter still over the shallows)
    ("NearColor", g.vector("NearColor", (0.02, 0.22, 0.66), "Sea")),
    ("FarColor", g.vector("FarColor", (0.17, 0.52, 0.96), "Sea")),
    ("FarPower", g.scalar("FarPower", 3.0, "Sea")),
    ("GlintColor", g.vector("GlintColor", (0.9, 0.97, 1.0), "Sea")),
    ("GlintSize", g.scalar("GlintSize", 900.0, "Sea")),
    ("GlintSpeed", g.scalar("GlintSpeed", 0.12, "Sea")),
    ("GlintThreshold", g.scalar("GlintThreshold", 0.8, "Sea")),
    ("GlintAmount", g.scalar("GlintAmount", 0.9, "Sea")),
    ("WaveSize", g.scalar("WaveSize", 2200.0, "Sea")),
    ("WaveStrokes", g.scalar("WaveStrokes", 0.35, "Sea")),
    ("StrokeColor", g.vector("StrokeColor", (0.6, 0.85, 1.0), "Sea")),
    # set per stage by AEFPToonLook (only region 1 has the island)
    ("IslandOn", g.scalar("IslandOn", 1.0, "Shore")),
    ("IslandCenter", g.vector("IslandCenter", (0.0, 0.0, 0.0), "Shore")),
    ("IslandFlat", g.scalar("IslandFlat", 30.0, "Shore")),
    ("IslandBeach", g.scalar("IslandBeach", 1.0, "Shore")),
    ("IslandPhase", g.scalar("IslandPhase", 0.0, "Shore")),
    ("Island2On", g.scalar("Island2On", 0.0, "Shore")),
    ("Island2Center", g.vector("Island2Center", (0.0, 0.0, 0.0), "Shore")),
    ("Island2Flat", g.scalar("Island2Flat", 30.0, "Shore")),
    ("Island2Beach", g.scalar("Island2Beach", 1.0, "Shore")),
    ("Island2Phase", g.scalar("Island2Phase", 0.0, "Shore")),
    ("ShallowColor", g.vector("ShallowColor", (0.18, 0.7, 0.9), "Shore")),
    ("ShallowDepth", g.scalar("ShallowDepth", 3.0, "Shore")),
    ("FoamColor", g.vector("FoamColor", (0.92, 0.97, 1.0), "Shore")),
    ("FoamDepth", g.scalar("FoamDepth", 0.2, "Shore")),
    ("FoamSpeed", g.scalar("FoamSpeed", 1.1, "Shore")),
])
g.finish(c, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# ---------------------------------------------------------------- sand
# The island in the anime look: flat painted sand (no grain or dimples to fight the cel shading), dry to wet toward the
# waterline by the island mesh's vertex red (AEFPStage::BuildIsland).
mat = fresh("M_EFP_AnimeSand")
g = Graph(mat)
# (the island's vertex red runs from 0 at 0.3 m down to 1 at 1.7 m down, for the realistic sand's long wet slope:
# the painted beach stays dry and white down to a thin wet band just above the waterline at -2 m)
lerp_n = g.custom("EFP anime sand", "return lerp(Dry.rgb, Wet.rgb, saturate((VC.r - WetFrom) / (1.0 - WetFrom)));",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, [
    ("VC", (g.node(unreal.MaterialExpressionVertexColor), "")),
    # (a warm peach beige: the second reference's sunlit sand is (251,230,211); the old (0.82, 0.77, 0.66) came out cream)
    ("Dry", g.vector("DrySand", (0.86, 0.74, 0.62), "Sand")),
    ("Wet", g.vector("WetSand", (0.6, 0.58, 0.55), "Sand")),
    ("WetFrom", g.scalar("WetFrom", 0.82, "Sand")),
])
rough = g.node(unreal.MaterialExpressionConstant, -500)
rough.set_editor_property("r", 1.0)
spec = g.node(unreal.MaterialExpressionConstant, -500)
spec.set_editor_property("r", 0.1)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
g.finish(lerp_n, unreal.MaterialProperty.MP_BASE_COLOR)

log.close()
