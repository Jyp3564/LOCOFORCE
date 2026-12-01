"""Exports one of the user's Blender characters for the character select (2026-11-24) as an FBX the Unreal import
(Tools/Characters/import_characters.py) takes, plus its textures and a materials.json describing each slot.

  blender.exe -b <file.blend> --python Tools/Characters/export_blend_character.py -- <out dir> [hair_keep=N]

- keeps the armature and the meshes skinned to it (cameras, lights, the floor, hidden colliders go);
- curve hair (Blender hair curves, e.g. Pomiya's) has no FBX form: its evaluated strands are thinned (every Nth,
  hair_keep, default 6), resampled and turned into flat ribbons facing out from the head, skinned to the head bone;
  the hair's surface mesh is kept as a dark cap under them;
- objects parented to a bone are re-parented to the armature and skinned to that bone (Unreal skins them then);
- the armature's own scale (0.01 on a model that came in from cm) is applied; then the root bone is laid along +Y
  (identity bone matrix) and the rig put in centimetres (scene unit 0.01), so Unreal's root bone has no turn and no scale (a metre FBX
  gave it x100 - every clip holding the root still, all of the game's, shrank the body onto the pelvis);
- every image a kept material uses is written from its packed bytes into <out>/tex (lossless), and materials.json
  says what feeds each slot's base colour, normal, roughness, specular and opacity (Principled BSDF links / values).
"""
import json
import math
import os
import sys

import bpy
import mathutils

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0]) if argv else os.path.join(os.path.dirname(bpy.data.filepath), "export")
HAIR_KEEP = 6
HAIR_POINTS = 10
for a in argv[1:]:
    if a.startswith("hair_keep="):
        HAIR_KEEP = max(1, int(a.split("=", 1)[1]))
    if a.startswith("hair_points="):
        HAIR_POINTS = max(3, int(a.split("=", 1)[1]))
TEX = os.path.join(OUT, "tex")
os.makedirs(TEX, exist_ok=True)
NAME = os.path.splitext(os.path.basename(bpy.data.filepath))[0]


def log(*a):
    print("[export_char]", *a)


scene = bpy.context.scene
arm = next(o for o in scene.objects if o.type == "ARMATURE")
log("armature", arm.name, "scale", tuple(arm.scale), "bones", len(arm.data.bones))
if arm.parent:
    # (a model brought back from Unreal, e.g. RYU_PERF: the armature under an empty carrying the 0.01) the armature
    # takes its world transform itself, applied below with its scale
    mw = arm.matrix_world.copy()
    arm.parent = None
    arm.matrix_world = mw
    log("armature unparented, scale now", tuple(round(s, 4) for s in arm.scale))
if arm.name != "Armature":
    # Unreal's FBX import drops a node named "Armature"; any other name comes in as an extra bone over the rig
    arm.name = "Armature"


def head_bone_name():
    for n in ("head", "Head", "CC_Base_Head"):
        if n in arm.data.bones:
            return n
    return arm.data.bones[0].name


HEAD = head_bone_name()


def skin_to_bone(obj, bone):
    """Re-parents obj to the armature (keeping where it is) and skins every vertex fully to bone."""
    mw = obj.matrix_world.copy()
    obj.parent = arm
    obj.parent_type = "OBJECT"
    obj.parent_bone = ""
    obj.matrix_world = mw
    for vg in list(obj.vertex_groups):
        obj.vertex_groups.remove(vg)
    vg = obj.vertex_groups.new(name=bone)
    vg.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    for m in [m for m in obj.modifiers if m.type == "ARMATURE"]:
        obj.modifiers.remove(m)
    mod = obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm


# ----- hair curves -> ribbons -----

dg = bpy.context.evaluated_depsgraph_get()
head_mw = arm.matrix_world @ arm.data.bones[HEAD].matrix_local
head_centre = head_mw.translation.copy()
# a little above the head bone (it sits low, at the top of the neck): the middle of the skull
head_centre.z += 0.07
hair_objs = [o for o in scene.objects if o.type == "CURVES" and not o.hide_render]
hair_mats = {}
ribbon_verts, ribbon_faces, ribbon_uvs, ribbon_mat = [], [], [], []
total_in = 0


def resample(pts, n):
    if len(pts) <= 2 or len(pts) == n:
        return pts
    seg = [0.0]
    for i in range(1, len(pts)):
        seg.append(seg[-1] + (pts[i] - pts[i - 1]).length)
    L = seg[-1]
    if L <= 1e-9:
        return pts[:1] * n
    out = []
    j = 0
    for k in range(n):
        s = L * k / (n - 1)
        while j < len(seg) - 2 and seg[j + 1] < s:
            j += 1
        t = (s - seg[j]) / max(1e-9, seg[j + 1] - seg[j])
        out.append(pts[j].lerp(pts[j + 1], min(1.0, max(0.0, t))))
    return out


for o in hair_objs:
    ev = o.evaluated_get(dg)
    cd = ev.data
    pos = cd.attributes["position"].data
    mw = ev.matrix_world
    mats = [m for m in cd.materials if m]
    mname = mats[0].name if mats else "Hair"
    if mname not in hair_mats:
        hair_mats[mname] = len(hair_mats)
    mi = hair_mats[mname]
    curves = cd.curves
    total_in += len(curves)
    for ci in range(0, len(curves), HAIR_KEEP):
        c = curves[ci]
        f, n = c.first_point_index, c.points_length
        if n < 2:
            continue
        pts = [mw @ pos[f + i].vector for i in range(n)]
        pts = resample(pts, min(HAIR_POINTS, max(3, n)))
        L = sum((pts[i] - pts[i - 1]).length for i in range(1, len(pts)))
        if L < 0.004:
            continue
        base = len(ribbon_verts)
        m = len(pts)
        for i, p in enumerate(pts):
            tan = (pts[min(i + 1, m - 1)] - pts[max(i - 1, 0)]).normalized()
            out = (p - head_centre)
            out = (out - tan * out.dot(tan))
            if out.length < 1e-6:
                out = mathutils.Vector((0, 0, 1))
            out.normalize()
            side = tan.cross(out).normalized()
            k = i / (m - 1)
            w = 0.5 * (0.0032 * (1.0 - k) + 0.0009 * k)  # half width, metres: 3.2 mm at the root to 0.9 at the tip
            ribbon_verts.append(p - side * w)
            ribbon_verts.append(p + side * w)
            ribbon_uvs.append((0.0, k))
            ribbon_uvs.append((1.0, k))
        for i in range(m - 1):
            a = base + 2 * i
            ribbon_faces.append((a, a + 1, a + 3, a + 2))
            ribbon_mat.append(mi)

if hair_objs:
    log("hair: %d curves in, %d ribbons, %d verts" % (total_in, len(ribbon_faces) // max(1, HAIR_POINTS - 1), len(ribbon_verts)))
    me = bpy.data.meshes.new("Hair_Ribbons")
    me.from_pydata([tuple(v) for v in ribbon_verts], [], ribbon_faces)
    uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        for li in poly.loop_indices:
            uv.data[li].uv = ribbon_uvs[me.loops[li].vertex_index]
    for poly, mi in zip(me.polygons, ribbon_mat):
        poly.material_index = mi
        poly.use_smooth = True
    for mname in sorted(hair_mats, key=lambda k: hair_mats[k]):
        me.materials.append(bpy.data.materials[mname])
    me.update()
    hair_obj = bpy.data.objects.new("Hair_Ribbons", me)
    scene.collection.objects.link(hair_obj)
    skin_to_bone(hair_obj, HEAD)
    # the hair's surface (the strands grow from it): a dark cap under them, so no scalp shows between ribbons
    for s in {o.data.surface for o in hair_objs if o.data.surface}:
        sev = s.evaluated_get(dg)
        cap = bpy.data.meshes.new_from_object(sev)
        cap.transform(s.matrix_world)
        for v in cap.vertices:  # 1 mm out along the normal, clear of the head
            v.co += v.normal * 0.001
        cap.materials.clear()
        cap.materials.append(bpy.data.materials[sorted(hair_mats, key=lambda k: hair_mats[k])[0]])
        for poly in cap.polygons:
            poly.material_index = 0
        cap_obj = bpy.data.objects.new("Hair_Cap", cap)
        scene.collection.objects.link(cap_obj)
        cap_obj.matrix_world = mathutils.Matrix.Identity(4)
        skin_to_bone(cap_obj, HEAD)
        bpy.data.objects.remove(s, do_unlink=True)
    for o in hair_objs:
        bpy.data.objects.remove(o, do_unlink=True)

# ----- what goes -----

for o in list(scene.objects):
    if o == arm:
        continue
    skinned = o.type == "MESH" and (o.parent == arm or any(m.type == "ARMATURE" and m.object == arm for m in o.modifiers))
    if not skinned or o.hide_render or o.hide_get():
        log("drop", o.name, o.type)
        bpy.data.objects.remove(o, do_unlink=True)
        continue
    if o.parent == arm and o.parent_type == "BONE":
        log("bone-parented -> skinned to", o.parent_bone, ":", o.name)
        skin_to_bone(o, o.parent_bone)
    elif not any(m.type == "ARMATURE" for m in o.modifiers):
        log("parented but unskinned -> skinned to root:", o.name)
        skin_to_bone(o, arm.data.bones[0].name)

# ----- plain metres: the armature's scale (and any rotation) applied, children with it -----

meshes = [o for o in scene.objects if o.type == "MESH"]
for o in meshes:  # a mesh shared between objects can't take an applied transform
    if o.data.users > 1:
        o.data = o.data.copy()
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = arm
if any(abs(s - 1.0) > 1e-6 for s in arm.scale) or any(abs(r) > 1e-6 for r in arm.rotation_euler):
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    log("applied armature transform")
bpy.ops.object.select_all(action="DESELECT")
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
for o in meshes:
    log("mesh %-28s dims %s verts %d mats %s" % (o.name, tuple(round(d, 3) for d in o.dimensions), len(o.data.vertices),
                                                 [m.name for m in o.data.materials if m]))
head = arm.matrix_world @ arm.data.bones[HEAD].head_local
log("head bone at", tuple(round(v, 3) for v in head))

# ----- a root bone Unreal reads as no turn and no scale -----
# The game holds the root bone still at identity (the body follows the actor), so it must be identity in the
# reference pose too: a root standing up (+Z) came in turned 90 degrees, and a metre scene came in with x100 on the
# root. So the root is laid along +Y with no roll (its bone matrix the identity, as Lily's came in), and the whole rig is put in centimetres (scene unit 0.01, everything x100,
# applied): the FBX is then written in cm with nothing on its nodes.
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
tops = [eb for eb in arm.data.edit_bones if eb.parent is None]
if len(tops) != 1 or tops[0].name != "root":
    # (Unreal's mannequin rig as it comes out of Unreal: pelvis, ik_foot_root, ik_hand_root at the top) one root bone
    # at the feet over them, as the game holds still
    rb = arm.data.edit_bones.new("root")
    rb.head = (0.0, 0.0, 0.0)
    rb.tail = (0.0, 0.1, 0.0)
    for eb in tops:
        eb.parent = rb
    log("added root bone over", [eb.name for eb in tops])
for eb in arm.data.edit_bones:
    if eb.parent is None:
        length = max((eb.tail - eb.head).length, 0.1)
        eb.tail = eb.head + mathutils.Vector((0.0, length, 0.0))
        eb.roll = 0.0
        log("root bone", eb.name, "laid along +Y")
bpy.ops.object.mode_set(mode="OBJECT")
for b in arm.data.bones:
    if b.parent is None:
        log("root matrix", [tuple(round(v, 3) for v in r) for r in b.matrix_local.to_3x3()])
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 0.01
arm.scale = (100.0, 100.0, 100.0)
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
bpy.ops.object.select_all(action="DESELECT")
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
log("in cm: head bone at", tuple(round(v, 1) for v in arm.matrix_world @ arm.data.bones[HEAD].head_local),
    "meshes", [(o.name, tuple(round(d, 1) for d in o.dimensions)) for o in meshes][:3])

# ----- textures and material description -----


def image_file(img):
    if img is None:
        return None
    base = "".join(ch if ch.isalnum() or ch in "-_" else "_" for ch in os.path.splitext(img.name)[0])
    if img.packed_file:
        data = img.packed_file.data
        ext = ".png" if data[:4] == b"\x89PNG" else ".jpg" if data[:2] == b"\xff\xd8" else ".tga"
        path = os.path.join(TEX, base + ext)
        with open(path, "wb") as f:
            f.write(data)
        return os.path.basename(path)
    src = bpy.path.abspath(img.filepath)
    if os.path.isfile(src):
        ext = os.path.splitext(src)[1].lower()
        path = os.path.join(TEX, base + ext)
        with open(src, "rb") as fi, open(path, "wb") as fo:
            fo.write(fi.read())
        return os.path.basename(path)
    log("MISSING image", img.name, img.filepath)
    return None


def image_extra(link, extra):
    """What the image node at the end of link gives: which of its outputs (Color / Alpha) and the UV scale of a
    Mapping node on its Vector input (the mesh-hair packs tile their normal / specular maps across the strands)."""
    n = link.from_node
    extra["socket"] = link.from_socket.name
    v = n.inputs["Vector"]
    if v.is_linked and v.links[0].from_node.type == "MAPPING":
        s = v.links[0].from_node.inputs["Scale"].default_value
        if abs(s[0] - 1.0) > 1e-4 or abs(s[1] - 1.0) > 1e-4:
            extra["uv_scale"] = [s[0], s[1]]
    return n.image, extra


def upstream_image(sock):
    """The image feeding this socket, through Normal Map / Bump / Math(add) / Color Ramp / Mix(multiply) nodes; plus
    the add / scale / tint and which image output (Color / Alpha) it is."""
    if not sock.is_linked:
        return None, {}
    link = sock.links[0]
    n = link.from_node
    extra = {}
    for _ in range(4):
        if n.type == "TEX_IMAGE":
            return image_extra(link, extra)
        if n.type == "MIX" and n.data_type == "RGBA" and n.blend_type == "MULTIPLY":
            # a tint: the image times a colour (the mesh-hair packs' "Hair Tint")
            cols = [i for i in n.inputs if i.type == "RGBA" and i.name in ("A", "B")]
            lk = [i for i in cols if i.is_linked]
            un = [i for i in cols if not i.is_linked]
            fac = n.inputs[0].default_value if not n.inputs[0].is_linked else 1.0
            if un:
                t = un[0].default_value
                extra["tint"] = [1.0 + (t[k] - 1.0) * fac for k in range(3)]
            if not lk:
                return None, extra
            link = lk[0].links[0]
            n = link.from_node
            continue
        if n.type == "NORMAL_MAP":
            extra["strength"] = n.inputs["Strength"].default_value
            if not n.inputs["Color"].is_linked:
                return None, extra
            link = n.inputs["Color"].links[0]
            n = link.from_node
        elif n.type == "BUMP":
            extra["bump"] = True
            return None, extra
        elif n.type == "MATH" and n.operation == "ADD":
            lk = [i for i in n.inputs[:2] if i.is_linked]
            un = [i for i in n.inputs[:2] if not i.is_linked]
            if un:
                extra["add"] = un[0].default_value
            if not lk:
                return None, extra
            link = lk[0].links[0]
            n = link.from_node
        elif n.type == "VALTORGB":
            extra["ramp"] = [list(e.color[:3]) for e in n.color_ramp.elements]
            return None, extra
        else:
            return None, extra
    return None, extra


materials = {}
for o in meshes:
    for m in o.data.materials:
        if not m or m.name in materials:
            continue
        d = {"base_color": [0.8, 0.8, 0.8], "roughness": 0.5, "metallic": 0.0, "specular": 0.5, "two_sided": False}
        nt = m.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None) if nt else None
        hair = next((n for n in nt.nodes if n.type == "BSDF_HAIR_PRINCIPLED"), None) if nt else None
        if bsdf:
            bc = bsdf.inputs["Base Color"]
            img, ex = upstream_image(bc)
            d["base_color"] = list(bc.default_value[:3])
            if img:
                d["base_tex"] = image_file(img)
                if "tint" in ex:
                    d["base_tint"] = ex["tint"]
            img, ex = upstream_image(bsdf.inputs["Normal"])
            if img:
                d["normal_tex"] = image_file(img)
                d["normal_strength"] = ex.get("strength", 1.0)
                if "uv_scale" in ex:
                    d["normal_uv"] = ex["uv_scale"]
            r = bsdf.inputs["Roughness"]
            img, ex = upstream_image(r)
            d["roughness"] = r.default_value
            if img:
                d["rough_tex"] = image_file(img)
                d["rough_add"] = ex.get("add", 0.0)
            d["metallic"] = bsdf.inputs["Metallic"].default_value
            s = bsdf.inputs["Specular IOR Level"]
            d["specular"] = s.default_value
            img, ex = upstream_image(s)
            if img:
                d["spec_tex"] = image_file(img)
                if "uv_scale" in ex:
                    d["spec_uv"] = ex["uv_scale"]
            a = bsdf.inputs["Alpha"]
            img, ex = upstream_image(a)
            if img:
                d["opacity_tex"] = image_file(img)
                d["opacity_channel"] = "A" if ex.get("socket") == "Alpha" else "R"
                d["two_sided"] = True
            elif a.default_value < 0.99:
                d["alpha"] = a.default_value
        elif hair:
            _, ex = upstream_image(hair.inputs["Color"])
            ramp = ex.get("ramp")
            col = ramp[-1] if ramp else list(hair.inputs["Color"].default_value[:3])
            d.update({"base_color": col, "roughness": 0.35, "specular": 0.5, "two_sided": True, "hair": True})
        if m.name in hair_mats:
            d["two_sided"] = True
            d["hair"] = True
        materials[m.name] = d

with open(os.path.join(OUT, "materials.json"), "w", encoding="utf-8") as f:
    json.dump({"source": bpy.data.filepath, "head_bone": HEAD, "materials": materials}, f, indent=1)
log("materials", json.dumps(materials, indent=1))

# ----- FBX -----

bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = arm
fbx = os.path.join(OUT, NAME + ".fbx")
bpy.ops.export_scene.fbx(
    filepath=fbx, use_selection=True, object_types={"ARMATURE", "MESH"}, use_mesh_modifiers=True,
    mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, use_armature_deform_only=False,
    apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", path_mode="STRIP", embed_textures=False,
    use_custom_props=False, armature_nodetype="NULL")
log("wrote", fbx, os.path.getsize(fbx))
