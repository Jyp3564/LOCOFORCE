# FAproject - the Demon Bull in parts (2026-11-26, the user: the weak points are its head and its weapon, each with the
# Melee Weapon Aura VFX pack's effect on it, and the part that is struck vanishes).
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<repo>/Tools/Boss/make_demon_parts.py"
#       -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi
# -> /Game/EFP/Boss: SK_DemonBody, SK_DemonHead, SK_DemonWeapon, M_EFP_WeakPointOverlay, MI_EFP_WeakPointOverlay(_Noise)
#    Saved/make_demon_parts.log
#
#  - The three meshes are SK_Demon's own triangles (the same mesh as the user's Idle.blend: 9,528 vertices) shared out
#    by the bone each follows - the head (D_Head: the skull, helmet and horns, which hang free of the body), the weapon
#    (B_Weapon_*: haft, chain, mace), the rest - on SK_Demon's skeleton, so the body's pose drives all three (leader
#    pose) and NobleThief's retargeted clips still fit. A part is hidden by hiding its component.
#  - M_EFP_WeakPointOverlay is the pack's M_WeaponOverlay made to be worn as a skeletal mesh's overlay material: its
#    colour comes from a parameter ("Aura Color") where the pack's took a Niagara particle's, and it may be used on
#    skeletal meshes. Its two instances are the pack's V1 pair, their patterns on UV 0 (the pack wants a second unwrap
#    on UV 1), their glow even over the part (the pack's brightens along a blade toward its tip).
import unreal

OUT = unreal.Paths.project_saved_dir() + "make_demon_parts.log"
open(OUT, "w").close()


def log(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


def first(r, cls):
    if isinstance(r, tuple):
        for x in r:
            if isinstance(x, cls):
                return x
        return None
    return r if isinstance(r, cls) else None


SRC = "/Game/Assets/Characters/Demon/SK_Demon"
DIR = "/Game/EFP/Boss"
PACK = "/Game/Assets/VFX/MeleeWeaponAura_VFX/Materials"
HEAD = ("D_Head", "FX_Top", "FX_Top_end")
WEAPON = ("B_Weapon_handle", "B_Weapon01", "B_Weapon02", "B_Weapon03", "B_Weapon04", "B_Weapon05", "B_Weapon05_end")

eas = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
MEL = unreal.MaterialEditingLibrary
A = unreal.GeometryScript_AssetUtils
S = unreal.GeometryScript_MeshSelection
Q = unreal.GeometryScript_MeshQueries
L = unreal.GeometryScript_List
BW = unreal.GeometryScript_BoneWeights
NA = unreal.GeometryScript_NewAssetUtils
TRIS = unreal.GeometryScriptMeshSelectionType.TRIANGLES


def make_meshes():
    sk = unreal.load_asset(SRC)
    skeleton = sk.get_editor_property("skeleton")
    demon_mat = sk.materials[0].material_interface
    mod = unreal.SkeletonModifier()
    mod.set_skeletal_mesh(sk)
    names = [str(n) for n in mod.get_all_bone_names()]

    def copy():
        dm = unreal.DynamicMesh()
        A.copy_mesh_from_skeletal_mesh(sk, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        return dm

    base = copy()
    prof = unreal.GeometryScriptBoneWeightProfile()
    nv = Q.get_vertex_count(base)
    part = []  # per vertex: 0 body, 1 head, 2 weapon
    for v in range(nv):
        bw = first(BW.get_largest_vertex_bone_weight(base, v, prof), unreal.GeometryScriptBoneWeight)
        n = names[bw.bone_index] if bw and 0 <= bw.bone_index < len(names) else ""
        part.append(1 if n in HEAD else 2 if n in WEAPON else 0)
    tris = L.convert_triangle_list_to_array(first(Q.get_all_triangle_indices(base, False), unreal.GeometryScriptTriangleList))
    of = []  # per triangle
    for t in tris:
        votes = [part[t.x], part[t.y], part[t.z]]
        of.append(max((1, 2, 0), key=votes.count))
    log("verts %d (head %d, weapon %d), tris %d (head %d, weapon %d)" % (nv, part.count(1), part.count(2), len(of), of.count(1), of.count(2)))

    for which, name in ((0, "SK_DemonBody"), (1, "SK_DemonHead"), (2, "SK_DemonWeapon")):
        dm = copy()
        drop = [i for i, p in enumerate(of) if p != which]
        sel = first(S.convert_index_array_to_mesh_selection(dm, drop, TRIS), unreal.GeometryScriptMeshSelection)
        unreal.GeometryScript_MeshEdits.delete_selected_triangles_from_mesh(dm, sel)
        box = Q.get_mesh_bounding_box(dm)
        dst = DIR + "/" + name
        if eas.does_asset_exist(dst):
            log("  deleting the old %s: %s" % (dst, eas.delete_asset(dst)))
        # A copy of SK_Demon itself with the other parts' triangles taken out: its skeleton, bind pose and bone order
        # stay exactly the model's. (A new skeletal mesh made from the cut mesh came out with its skin torn: its bones
        # were numbered by the skeleton asset, the weights by the mesh.)
        new = eas.duplicate_asset(SRC, dst) or unreal.load_asset(dst)
        log("  copy of the model: %s" % new)
        copt = unreal.GeometryScriptCopyMeshToAssetOptions()
        copt.enable_recompute_normals = False
        copt.enable_recompute_tangents = False
        copt.replace_materials = False
        res = A.copy_mesh_to_skeletal_mesh(dm, new, copt, unreal.GeometryScriptMeshWriteLOD())
        log("  written back: %s" % (res,))
        eas.save_loaded_asset(new)
        log("%s: %d tris, bounds %s .. %s, same skeleton %s, materials %s" % (dst, dm.get_triangle_count(), box.min, box.max,
            new.get_editor_property("skeleton") == skeleton,
            [m.material_interface.get_name() if m.material_interface else None for m in new.materials]))


def make_materials():
    dst = DIR + "/M_EFP_WeakPointOverlay"
    if eas.does_asset_exist(dst):
        eas.delete_asset(dst)
    mat = eas.duplicate_asset(PACK + "/M_WeaponOverlay", dst)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    # The colour: a parameter where the pack's read the Niagara particle's.
    def node(n):
        return unreal.find_object(None, "%s.M_EFP_WeakPointOverlay:%s" % (dst, n))
    col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -2600, 600)
    col.set_editor_property("parameter_name", "Aura Color")
    col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.5, 0.04, 1.0))
    m5, m3 = node("MaterialExpressionMultiply_5"), node("MaterialExpressionMultiply_3")
    log("rewiring %s, %s" % (m5, m3))
    MEL.connect_material_expressions(col, "", m5, "A")
    MEL.connect_material_expressions(col, "A", m3, "A")
    old = node("MaterialExpressionParticleColor_0")
    if old:
        MEL.delete_material_expression(mat, old)
    MEL.recompile_material(mat)
    eas.save_loaded_asset(mat)

    for src, name in [("/MI_WeaponOverlay/V1/MI_WeaponOverlay_1", "MI_EFP_WeakPointOverlay"),
                      ("/MI_WeaponOverlay/Noise/V1/MI_WeaponOverlayNoise_1", "MI_EFP_WeakPointOverlay_Noise")]:
        d = DIR + "/" + name
        if eas.does_asset_exist(d):
            eas.delete_asset(d)
        mi = eas.duplicate_asset(PACK + src, d)
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_static_switch_parameter_value(mi, "Use UV Map 0", True)
        # Base Control: glow = (height^power * R - G) * A. Even over the part: R 0, G -1.
        was = MEL.get_material_instance_vector_parameter_value(mi, "Base Control")
        MEL.set_material_instance_vector_parameter_value(mi, "Base Control", unreal.LinearColor(0.0, -1.0, was.b, was.a))
        MEL.update_material_instance(mi)
        eas.save_loaded_asset(mi)
        log("made %s (Base Control %s -> even x%.1f; switches %s)" % (d, was, was.a,
            [(str(n), MEL.get_material_instance_static_switch_parameter_value(mi, n)) for n in MEL.get_static_switch_parameter_names(mi) if "UV Map" not in str(n)]))
    # (the first try's leftovers: the head as a static mesh for the pack's Niagara mesh emitters)
    for old in ("SM_DemonHead", "M_EFP_Unseen"):
        if eas.does_asset_exist(DIR + "/" + old):
            eas.delete_asset(DIR + "/" + old)
            log("removed %s" % old)


for step in (make_meshes, make_materials):
    try:
        step()
    except Exception as e:
        import traceback
        log("FAILED in %s: %s\n%s" % (step.__name__, e, traceback.format_exc()))
        for fn in (S.convert_index_array_to_mesh_selection, NA.create_new_skeletal_mesh_asset_from_mesh, Q.get_all_triangle_indices, L.convert_triangle_list_to_array):
            log("%s: %s" % (fn.__name__, fn.__doc__))
        log("skel opts: %s" % [x for x in dir(unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions) if not x.startswith("_")][:40])
