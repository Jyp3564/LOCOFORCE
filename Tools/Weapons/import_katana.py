"""Imports the trooper's katana (the user's tetsunami-katana.zip, a Sketchfab model: SourceArt/Weapons/Katana) as
/Game/EFP/Weapons/Katana/SM_Katana with its material M_Katana (textures T_Katana_*).

The FBX is a display scene: two swords and two scabbards lying on a stand over a cloth, at an angle. Only the first
sword (BlueWave_Katana_01) is kept. Its own frame is found from the geometry -
  X: the long axis, toward the tip (the narrow end);
  Z: toward the cutting edge (in the middle of the blade, the side where it is thinnest);
  origin: on the axis 6 cm behind the guard (the widest cross-section), where the right fist holds it -
and the FBX is imported a second time with that frame as the import transform, so the mesh is stored in it.

Run headless (works with the editor open):
  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Weapons/import_katana.py"
"""
import math
import os
import unreal

PROJECT = os.path.dirname(unreal.Paths.project_content_dir().rstrip("/"))
SRC = os.path.join(PROJECT, "SourceArt", "Weapons", "Katana")
FBX = os.path.join(SRC, "Katana_Sketchfab.fbx")
DEST = "/Game/EFP/Weapons/Katana"
STAGING = DEST + "/_Import"
SWORD_NODE = "BlueWave_Katana_01"
GRIP_BEHIND_GUARD = 6.0  # cm
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[import_katana] " + msg)


# ----- small vector maths (no numpy in the editor's Python) -----

def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a))
    return mul(a, 1.0 / l) if l > 1e-9 else a
def mean(pts):
    n = float(len(pts))
    return (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)


def principal_axes(pts):
    """Eigenvectors of the covariance, largest spread first (Jacobi)."""
    m = mean(pts)
    c = [[0.0] * 3 for _ in range(3)]
    for p in pts:
        d = sub(p, m)
        for i in range(3):
            for j in range(3):
                c[i][j] += d[i] * d[j]
    v = [[1.0 if i == j else 0.0 for j in range(3)] for i in range(3)]
    for _ in range(60):
        p, q = max(((0, 1), (0, 2), (1, 2)), key=lambda ij: abs(c[ij[0]][ij[1]]))
        if abs(c[p][q]) < 1e-12:
            break
        theta = 0.5 * math.atan2(2 * c[p][q], c[q][q] - c[p][p])
        cs, sn = math.cos(theta), math.sin(theta)
        for k in range(3):
            ckp, ckq = c[k][p], c[k][q]
            c[k][p], c[k][q] = cs * ckp - sn * ckq, sn * ckp + cs * ckq
        for k in range(3):
            cpk, cqk = c[p][k], c[q][k]
            c[p][k], c[q][k] = cs * cpk - sn * cqk, sn * cpk + cs * cqk
        for k in range(3):
            vkp, vkq = v[k][p], v[k][q]
            v[k][p], v[k][q] = cs * vkp - sn * vkq, sn * vkp + cs * vkq
    order = sorted(range(3), key=lambda i: -c[i][i])
    return m, [norm((v[0][i], v[1][i], v[2][i])) for i in order]


def vertices(mesh):
    out = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, 0)
    return [(p.x, p.y, p.z) for p in out[0]]


def import_fbx(dest, translation=None, rotation=None):
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    d = opts.static_mesh_import_data
    d.combine_meshes = False
    d.generate_lightmap_u_vs = False
    d.auto_generate_collision = False
    if translation is not None:
        d.import_translation = translation
        d.import_rotation = rotation
    task = unreal.AssetImportTask()
    task.filename = FBX
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.options = opts
    ASSETS.import_asset_tasks([task])
    meshes = {}
    for p in task.imported_object_paths:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            meshes[a.get_name()] = a
    return meshes


def sword_frame(pts):
    """(origin, X toward the tip, Z toward the edge) of the sword in pts, plus lengths for the log."""
    m, axes = principal_axes(pts)
    x = axes[0]
    s = [dot(sub(p, m), x) for p in pts]
    lo, hi = min(s), max(s)

    def radius_near(a, b):
        sel = [p for p, si in zip(pts, s) if a <= si <= b]
        c = mean(sel)
        return max(math.sqrt(max(0.0, dot(sub(p, c), sub(p, c)) - dot(sub(p, c), x) ** 2)) for p in sel)

    if radius_near(lo, lo + 2.0) < radius_near(hi - 2.0, hi):  # the narrow end is the tip
        x = mul(x, -1.0)
        s = [-v for v in s]
        lo, hi = -hi, -lo

    # The guard: the 0.5 cm slice with the widest cross-section.
    best, guard = -1.0, lo
    t = lo
    while t < hi:
        if any(t <= si < t + 0.5 for si in s):
            r = radius_near(t, t + 0.5)
            if r > best:
                best, guard = r, t + 0.25
        t += 0.5

    # The blade's width direction: the widest spread across the axis, slice by slice (each slice centred on itself,
    # so the blade's curve does not count as width).
    blade_a = guard + 0.35 * (hi - guard)
    blade_b = guard + 0.65 * (hi - guard)
    slices = []
    a = blade_a
    while a < blade_b:
        sl = [p for p, si in zip(pts, s) if a <= si < a + 2.0]
        a += 2.0
        if len(sl) >= 8:
            c = mean(sl)
            slices.append([sub(sub(p, c), mul(x, dot(sub(p, c), x))) for p in sl])
    _, paxes = principal_axes([d for sl in slices for d in sl])
    w_axis = norm(sub(paxes[0], mul(x, dot(paxes[0], x))))
    th_axis = norm(cross(x, w_axis))

    # Edge, test 1: the side across the width where the blade is thinnest.
    thin = {1: [0.0, 0], -1: [0.0, 0]}
    for sl in slices:
        ws = [dot(d, w_axis) for d in sl]
        wmax = max(abs(v) for v in ws)
        for d, w in zip(sl, ws):
            if abs(w) > 0.6 * wmax:
                side = 1 if w > 0 else -1
                thin[side][0] += abs(dot(d, th_axis))
                thin[side][1] += 1
    t_pos = thin[1][0] / max(1, thin[1][1])
    t_neg = thin[-1][0] / max(1, thin[-1][1])
    by_thickness = 1 if t_pos < t_neg else -1
    # Edge, test 2: a katana's edge is on the outside of its curve, so the blade's middle bows toward it from the
    # straight line between the guard and the tip.
    def centre_at(at, half=2.0):
        # The blade is low-poly (vertex rings far apart along it): widen the window until it holds a ring or two.
        while True:
            sel = [p for p, si in zip(pts, s) if at - half <= si <= at + half]
            if len(sel) >= 6 or half > 30.0:
                return mean(sel)
            half *= 1.5
    g_c, tip_c = centre_at(guard + 4.0), centre_at(hi - 8.0)
    mid_c = centre_at(0.5 * (guard + hi))
    chord = add(g_c, mul(sub(tip_c, g_c), dot(sub(mid_c, g_c), sub(tip_c, g_c)) / dot(sub(tip_c, g_c), sub(tip_c, g_c))))
    bow = dot(sub(mid_c, chord), w_axis)
    by_curve = 1 if bow > 0 else -1
    z = w_axis if by_curve > 0 else mul(w_axis, -1.0)  # the curve is the stronger cue on a thin, low-poly edge

    # The grip point: on the handle's centre line, GRIP_BEHIND_GUARD toward the pommel from the guard.
    g = guard - GRIP_BEHIND_GUARD
    around = [p for p, si in zip(pts, s) if g - 1.5 <= si <= g + 1.5]
    c = mean(around)
    origin = add(c, mul(x, g - dot(sub(c, m), x)))
    info = ("length %.1f cm, guard %.1f cm from the pommel, tip %.1f cm from the grip; thickness at the +/- width "
            "side %.3f / %.3f cm -> edge %+d; bow %.2f cm -> edge %+d") % (
        hi - lo, guard - lo, hi - g, t_pos, t_neg, by_thickness, bow, by_curve)
    return origin, x, z, info


def make_texture(name, file_name, kind):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SRC, file_name)
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(DEST + "/" + name)
    tex.set_editor_property("max_texture_size", 2048)  # a prop in a fist: 4K is wasted
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)  # Sketchfab maps are OpenGL (+Y), Unreal wants -Y
    elif kind == "mask":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    EAL.save_loaded_asset(tex, False)
    return tex


def make_material(textures):
    path = DEST + "/M_Katana"
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    mel = unreal.MaterialEditingLibrary
    mat = ASSETS.create_asset("M_Katana", DEST, unreal.Material, unreal.MaterialFactoryNew())
    plan = [
        ("base", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "RGB", unreal.MaterialProperty.MP_BASE_COLOR),
        ("normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "RGB", unreal.MaterialProperty.MP_NORMAL),
        ("metallic", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "R", unreal.MaterialProperty.MP_METALLIC),
        ("roughness", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "R", unreal.MaterialProperty.MP_ROUGHNESS),
        ("ao", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION),
    ]
    for i, (key, sampler, out, prop) in enumerate(plan):
        node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, -200 + i * 260)
        node.set_editor_property("texture", textures[key])
        node.set_editor_property("sampler_type", sampler)
        mel.connect_material_property(node, out, prop)
    mel.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    return mat


# 1. Where the sword lies in the scene, and its own frame.
probe = import_fbx(STAGING)
pts = vertices(probe[SWORD_NODE])
origin, x, z, info = sword_frame(pts)
log("sword: " + info)
q = unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*x), unreal.Vector(*z)).quaternion()
q_inv = q.inversed()
t = q_inv.rotate_vector(unreal.Vector(*origin)) * -1.0
for m in probe.values():
    EAL.delete_loaded_asset(m)

# 2. Again with that frame as the import transform; keep the sword only.
final = import_fbx(STAGING, t, q_inv.rotator())
sword = final.pop(SWORD_NODE)
for m in final.values():
    EAL.delete_loaded_asset(m)
target = DEST + "/SM_Katana"
if EAL.does_asset_exist(target):
    EAL.delete_asset(target)
EAL.rename_loaded_asset(sword, target)
sword = unreal.load_asset(target)

# Check: the guard 6 cm ahead of the origin, the tip far out on +X, the edge on +Z.
check = vertices(sword)
xs = [p[0] for p in check]
_, _, _, info2 = sword_frame(check)
mid = [p for p in check if 30.0 < p[0] < 60.0]
log("stored: x %.1f .. %.1f, y %.1f .. %.1f, z %.1f .. %.1f (blade middle) | %s" % (
    min(xs), max(xs), min(p[1] for p in mid), max(p[1] for p in mid), min(p[2] for p in mid), max(p[2] for p in mid), info2))

# 3. Textures and material.
textures = {
    "base": make_texture("T_Katana_BaseColor", "KatanaBlueWave_albedo.jpg", "color"),
    "normal": make_texture("T_Katana_Normal", "KatanaBlueWave_normal.png", "normal"),
    "metallic": make_texture("T_Katana_Metallic", "KatanaBlueWave_metallic.jpg", "mask"),
    "roughness": make_texture("T_Katana_Roughness", "KatanaBlueWave_roughness.jpg", "mask"),
    "ao": make_texture("T_Katana_AO", "KatanaBlueWave_AO.jpg", "mask"),
}
mat = make_material(textures)
sword.set_material(0, mat)
EAL.save_loaded_asset(sword, False)
log("done: %s with %s" % (target, mat.get_path_name()))
