"""Imports the user's Blender characters (exported by Tools/Characters/export_blend_character.py into
SourceArt/Characters/<Name>) as skeletal meshes for the character select (2026-11-24):
/Game/EFP/Characters/<Name>/SK_<Name> (+ its skeleton and physics asset), its textures under Textures/ and one
material per slot under Materials/, built from materials.json (what fed the Principled BSDF in Blender).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Characters/import_characters.py [only=Grandma]" -unattended -nosplash -nullrhi

Writes Saved/import_characters.log (bones, height, which way the mesh faces, slots and their materials).
"""
import json
import os
import sys

import unreal

PROJECT = os.path.dirname(unreal.Paths.project_content_dir().rstrip("/"))
LOG = unreal.Paths.project_saved_dir() + "import_characters.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


CHARS = {
    "Grandma": "Grandma_UE5_v6.fbx",
    # Fab's KPOP RYU in her performance outfit with the user's head and a bun (RYU_PERF_ourface.blend)
    # (Lily, Hat and Bun were deleted on the user's word, 2026-11-24)
    "RyuPerf": "RYU_PERF_ourface.fbx",
}
# per-slot changes on top of what Blender said
TWEAKS = {
    # catchlights (the user, 2026-11-24): Blender gave the eyes no specular, so nothing showed in them; glossy and
    # reflective, the character key light (AEFPCharacterLights) and the sky glint in them
    "RyuPerf": {"Eye": {"specular": 1.0, "roughness": 0.16}},
}
MATS_ONLY = "materials" in sys.argv[1:]  # rebuild the materials on the mesh already in (no reimport)
# slots that keep a material already in the project instead of one built from materials.json (the .blend had the
# Fab body's slots without their textures)
USE_EXISTING = {
    "RyuPerf": {
        "MI_RYU_CLOTHES_PERFORMANCE_01": "/Game/KPOP_RYU/Materials/MI_RYU_CLOTHES_PERFORMANCE_01",
        "M_RYU_BODY": "/Game/KPOP_RYU/Materials/MI_RYU_BODY_01",
    },
}
ONLY = [a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("only=")]
if ONLY:
    CHARS = {k: v for k, v in CHARS.items() if k in ONLY[0].split(",")}

FRESH = "fresh" in sys.argv[1:]  # delete the character's assets (mesh, skeleton, textures, materials, its retargeted clips and rigs) first
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
ST = unreal.MaterialSamplerType


def import_mesh(fbx, dest, name):
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.create_physics_asset = True
    # A mesh already in keeps its skeleton (its retargeted clips and KatanaGrip socket sit on it; with the Tester
    # deleted, 2026-11-24, the clips can't be made again)
    old = unreal.load_asset(dest + "/" + name) if EAL.does_asset_exist(dest + "/" + name) else None
    opts.skeleton = old.get_editor_property("skeleton") if old else None
    log("  skeleton: %s" % (opts.skeleton.get_path_name() if opts.skeleton else "new"))
    d = opts.skeletal_mesh_import_data
    for prop, value in (('import_morph_targets', True),  # (the faces' shape keys: the blink, 2026-11-29)
                        ('use_t0_as_ref_pose', False), ('convert_scene', True),
                        ('import_meshes_in_bone_hierarchy', True),
                        ('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        try:
            d.set_editor_property(prop, value)
        except Exception as e:
            log('  (import option %s: %s)' % (prop, e))
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = opts
    ASSETS.import_asset_tasks([task])
    log("  imported: %s" % list(task.imported_object_paths))
    return unreal.load_asset(dest + "/" + name)


def import_texture(path, dest, name, kind):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(dest + "/" + name)
    tex.set_editor_property("max_texture_size", 2048)
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)  # Blender's maps are OpenGL (+Y); Unreal wants -Y
    elif kind == "mask":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
    EAL.save_loaded_asset(tex, False)
    return tex


def clean(s):
    return "".join(ch if ch.isalnum() else "_" for ch in s).strip("_")


def const(mat, value, x, y):
    if isinstance(value, (list, tuple)):
        n = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
        n.set_editor_property("constant", unreal.LinearColor(value[0], value[1], value[2], 1.0))
    else:
        n = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
        n.set_editor_property("r", float(value))
    return n


def sample(mat, tex, sampler, x, y, uv_scale=None):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    n.set_editor_property("texture", tex)
    n.set_editor_property("sampler_type", sampler)
    if uv_scale:  # Blender's Mapping node scale on the UVs (the hair packs tile their normal / specular maps)
        uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, x - 200, y)
        uv.set_editor_property("u_tiling", float(uv_scale[0]))
        uv.set_editor_property("v_tiling", float(uv_scale[1]))
        MEL.connect_material_expressions(uv, "", n, "UVs")
    return n


def build_material(dest, name, d, tex):
    path = dest + "/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    mat = ASSETS.create_asset(name, dest, unreal.Material, unreal.MaterialFactoryNew())
    y = -300
    base = None
    # base colour (times a tint: Blender's Multiply mix in front of the BSDF)
    if d.get("base_tex"):
        base = sample(mat, tex[d["base_tex"]], ST.SAMPLERTYPE_COLOR, -800, y)
        if d.get("base_tint"):
            mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, y)
            MEL.connect_material_expressions(base, "RGB", mul, "A")
            MEL.connect_material_expressions(const(mat, d["base_tint"], -600, y + 120), "", mul, "B")
            MEL.connect_material_property(mul, "", MP.MP_BASE_COLOR)
        else:
            MEL.connect_material_property(base, "RGB", MP.MP_BASE_COLOR)
    elif d.get("hair"):
        # darker at the root, a touch lighter to the tip (the ribbons' V runs root 0 -> tip 1)
        c = d["base_color"]
        uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, y)
        mask = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -750, y)
        mask.set_editor_property("r", False)
        mask.set_editor_property("g", True)
        MEL.connect_material_expressions(uv, "", mask, "")
        lerp = MEL.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -450, y)
        MEL.connect_material_expressions(const(mat, [v * 0.7 for v in c], -600, y - 80), "", lerp, "A")
        MEL.connect_material_expressions(const(mat, [v * 2.2 + 0.004 for v in c], -600, y + 40), "", lerp, "B")
        MEL.connect_material_expressions(mask, "", lerp, "Alpha")
        MEL.connect_material_property(lerp, "", MP.MP_BASE_COLOR)
    else:
        MEL.connect_material_property(const(mat, d["base_color"], -600, y), "", MP.MP_BASE_COLOR)
    y += 220
    # normal
    if d.get("normal_tex"):
        MEL.connect_material_property(sample(mat, tex[d["normal_tex"]], ST.SAMPLERTYPE_NORMAL, -600, y, d.get("normal_uv")), "RGB", MP.MP_NORMAL)
    y += 220
    # roughness (Blender's add on top of the map kept)
    if d.get("rough_tex"):
        r = sample(mat, tex[d["rough_tex"]], ST.SAMPLERTYPE_MASKS, -800, y)
        if abs(d.get("rough_add", 0.0)) > 1e-4:
            add = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -450, y)
            MEL.connect_material_expressions(r, "R", add, "A")
            MEL.connect_material_expressions(const(mat, d["rough_add"], -600, y + 120), "", add, "B")
            MEL.connect_material_property(add, "", MP.MP_ROUGHNESS)
        else:
            MEL.connect_material_property(r, "R", MP.MP_ROUGHNESS)
    else:
        MEL.connect_material_property(const(mat, d.get("roughness", 0.5), -600, y), "", MP.MP_ROUGHNESS)
    y += 220
    # specular (Blender's "Specular IOR Level" 0.5 is the plain 4 %, as Unreal's 0.5)
    if d.get("spec_tex"):
        MEL.connect_material_property(sample(mat, tex[d["spec_tex"]], ST.SAMPLERTYPE_MASKS, -600, y, d.get("spec_uv")), "R", MP.MP_SPECULAR)
    else:
        MEL.connect_material_property(const(mat, d.get("specular", 0.5), -600, y), "", MP.MP_SPECULAR)
    y += 220
    MEL.connect_material_property(const(mat, d.get("metallic", 0.0), -600, y), "", MP.MP_METALLIC)
    y += 220
    if d.get("opacity_tex"):
        ch = d.get("opacity_channel", "R")
        if base is not None and d["opacity_tex"] == d.get("base_tex"):
            op = base  # the colour map's own alpha (hair cards)
        else:
            kind = ST.SAMPLERTYPE_COLOR if ch == "A" else ST.SAMPLERTYPE_MASKS
            op = sample(mat, tex[d["opacity_tex"]], kind, -600, y)
        MEL.connect_material_property(op, ch, MP.MP_OPACITY_MASK)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("opacity_mask_clip_value", 0.33 if ch == "A" else 0.4)
    mat.set_editor_property("two_sided", bool(d.get("two_sided")))
    mat.set_editor_property("used_with_skeletal_mesh", True)
    # (the faces blink on morph targets, 2026-11-29: without this the game draws the default grey material over a
    # section the moment a morph moves it)
    mat.set_editor_property("used_with_morph_targets", True)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    return mat


for char, fbx_name in CHARS.items():
    src = os.path.join(PROJECT, "SourceArt", "Characters", char)
    dest = "/Game/EFP/Characters/" + char
    with open(os.path.join(src, "materials.json"), encoding="utf-8") as f:
        desc = json.load(f)
    log("== %s <- %s" % (char, os.path.join(src, fbx_name)))
    if FRESH:
        # the clips and rigs first (they hold the skeleton), then the character's own folder
        for a in ("/Game/EFP/Anims/" + char, "/Game/EFP/Anims/Rigs/RTG_Tester_to_" + char, "/Game/EFP/Anims/Rigs/IK_" + char, dest):
            try:
                if EAL.does_directory_exist(a):
                    log("  deleted %s: %s" % (a, EAL.delete_directory(a)))
                elif EAL.does_asset_exist(a):
                    log("  deleted %s: %s" % (a, EAL.delete_asset(a)))
            except Exception as e:
                log("  delete %s: %s" % (a, str(e).splitlines()[0]))
    for slot, t in TWEAKS.get(char, {}).items():
        if slot in desc["materials"]:
            desc["materials"][slot].update(t)
            log("  tweak %s: %s" % (slot, t))
    mesh = unreal.load_asset(dest + "/SK_" + char) if MATS_ONLY else import_mesh(os.path.join(src, fbx_name), dest, "SK_" + char)
    if not mesh:
        log("  IMPORT FAILED")
        continue

    # textures (each file once, by what it feeds)
    kinds = {}
    for d in desc["materials"].values():
        for key, kind in (("base_tex", "color"), ("normal_tex", "normal"), ("rough_tex", "mask"), ("spec_tex", "mask"),
                          ("opacity_tex", "mask")):
            if d.get(key) and kinds.get(d[key]) != "color":  # a colour map whose alpha is the opacity stays colour
                kinds[d[key]] = "color" if key == "opacity_tex" and d.get("opacity_channel") == "A" else kind
    tex = {}
    for file_name, kind in kinds.items():
        tname = "T_%s_%s" % (char, clean(os.path.splitext(file_name)[0]))
        tex[file_name] = import_texture(os.path.join(src, "tex", file_name), dest + "/Textures", tname, kind)
        log("  texture %s (%s) <- %s" % (tname, kind, file_name))

    # one material per slot
    mats = {}
    existing = USE_EXISTING.get(char, {})
    for slot, d in desc["materials"].items():
        if slot in existing:
            mats[slot] = unreal.load_asset(existing[slot])
            log("  slot %s keeps %s: %s" % (slot, existing[slot], mats[slot]))
            continue
        mats[slot] = build_material(dest + "/Materials", "M_%s_%s" % (char, clean(slot)), d, tex)
    slots = list(mesh.get_editor_property("materials"))
    for s in slots:
        slot = str(s.get_editor_property("material_slot_name"))
        m = mats.get(slot)
        if m is None:  # the importer may have changed the name (spaces, dots)
            m = next((v for k, v in mats.items() if clean(k).lower() == clean(slot).lower()), None)
        s.set_editor_property("material_interface", m)
        log("  slot %-36s -> %s" % (slot, m.get_name() if m else "NONE"))
    mesh.set_editor_property("materials", slots)
    EAL.save_loaded_asset(mesh, False)

    # what came in: bones, height, which way it faces (the game turns a mesh facing +Y onto the actor's +X)
    skel = mesh.get_editor_property("skeleton")
    pose = unreal.AnimPoseExtensions.get_reference_pose(skel)  # reference pose, component space via WORLD
    W = unreal.AnimPoseSpaces.WORLD
    def at(b):
        t = unreal.AnimPoseExtensions.get_ref_bone_pose(pose, b, W).translation
        return (round(t.x, 1), round(t.y, 1), round(t.z, 1))
    L = unreal.AnimPoseSpaces.LOCAL
    for b in ("root", "pelvis"):
        t = unreal.AnimPoseExtensions.get_ref_bone_pose(pose, b, L)
        log("  local %-6s t %s s %s" % (b, t.translation, t.scale3d))
    for b in ("root", "pelvis", "head", "hand_r", "foot_l", "ball_l"):
        try:
            log("  bone %-8s %s" % (b, at(b)))
        except Exception as e:
            log("  bone %-8s ? %s" % (b, e))
    b = mesh.get_bounds()
    log("  bounds origin %s extent %s" % (b.origin, b.box_extent))
    log("  skeleton %s, physics %s" % (skel.get_path_name(), mesh.get_editor_property("physics_asset")))
log("DONE")
