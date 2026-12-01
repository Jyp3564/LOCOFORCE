"""The title screen's tumbling pass (the user's multiple_backflip_v2.fbx, 2026-11-25) onto RyuPerf ("무대 류").

The FBX is a UE5 mannequin (SKM_Manny_Simple) clip, 127 frames at 24 fps: a run-up, a round-off, four back
handsprings and a high back salto, travelling ~18 m with the pelvis (no root motion). It is imported onto the 3D
Platformer bundle's Manny skeleton (same bone names), then retargeted onto RyuPerf through IK_PlatformerManny and
IK_RyuPerf (both kept from earlier retargets) as /Game/EFP/Anims/RyuPerf/AS_Title_Backflips.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/import_title_backflip.py" -unattended -nosplash -nullrhi

Writes Saved/import_title_backflip.log: per few frames where the pelvis, head and feet are (component space, cm), so
the title scene's numbers (when the salto leaves, how far the pass travels) can be checked.
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "import_title_backflip.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


FBX = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "SourceArt/Anims/multiple_backflip_v2.fbx"
PB = "/Game/3DPlatformerGameBundle/Demo/ThirdPersonAssets/Characters/Mannequins/Meshes/"
SRC_MESH = PB + "Manny_Simple_SK"
RIGS = "/Game/EFP/Anims/Rigs"
SRC_RIG = RIGS + "/IK_PlatformerManny"
TGT_MESH = "/Game/EFP/Characters/RyuPerf/SK_RyuPerf"
TGT_RIG = RIGS + "/IK_RyuPerf"
SRC_DIR = "/Game/EFP/Anims/Source"
SRC_NAME = "AS_Manny_MultipleBackflip"
OUT = "/Game/EFP/Anims/RyuPerf"
OUT_NAME = "AS_Title_Backflips"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
S = unreal.RetargetSourceOrTarget
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()


def fresh(folder, name, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)


src_mesh = unreal.load_asset(SRC_MESH)
tgt_mesh = unreal.load_asset(TGT_MESH)
log("fbx %s | source %s (%s) | target %s" % (FBX, src_mesh, src_mesh.skeleton if src_mesh else None, tgt_mesh))

# 1. the clip onto Manny's skeleton
o = unreal.FbxImportUI()
o.import_mesh = False
o.import_as_skeletal = True
o.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
o.import_materials = False
o.import_textures = False
o.import_animations = True
o.skeleton = src_mesh.skeleton
a = o.anim_sequence_import_data
for prop, value in (("convert_scene", True), ("import_bone_tracks", True), ("remove_redundant_keys", False),
                    ("use_default_sample_rate", False), ("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)):
    try:
        a.set_editor_property(prop, value)
    except Exception as e:
        log("  (anim import option %s: %s)" % (prop, e))
if eal.does_asset_exist(SRC_DIR + "/" + SRC_NAME):
    eal.delete_asset(SRC_DIR + "/" + SRC_NAME)
task = unreal.AssetImportTask()
task.filename = FBX
task.destination_path = SRC_DIR
task.destination_name = SRC_NAME
task.automated = True
task.replace_existing = True
task.save = True
task.options = o
tools.import_asset_tasks([task])
log("imported: %s" % list(task.imported_object_paths))
src_anim = None
for p in task.imported_object_paths:
    obj = unreal.load_asset(p)
    if isinstance(obj, unreal.AnimSequence):
        src_anim = obj
if src_anim is None:
    log("NO SOURCE CLIP")
    raise SystemExit(1)
if src_anim.get_path_name().split(".")[0] != SRC_DIR + "/" + SRC_NAME:
    eal.rename_asset(src_anim.get_path_name(), SRC_DIR + "/" + SRC_NAME)
    src_anim = unreal.load_asset(SRC_DIR + "/" + SRC_NAME)
log("source clip %s: %.3f s, %d frames" % (src_anim.get_path_name(), unreal.AnimationLibrary.get_sequence_length(src_anim),
                                          unreal.AnimationLibrary.get_num_frames(src_anim)))

# 2. the retargeter Manny -> RyuPerf (both rigs exist; chains fuzzy-mapped, aligned chain to chain)
src_rig = unreal.load_asset(SRC_RIG)
tgt_rig = unreal.load_asset(TGT_RIG)
rtg = fresh(RIGS, "RTG_PlatformerManny_to_RyuPerf", unreal.IKRetargeter, unreal.IKRetargetFactory())
r = unreal.IKRetargeterController.get_controller(rtg)
r.remove_all_ops()
r.add_default_ops()
r.set_ik_rig(S.SOURCE, src_rig)
r.set_ik_rig(S.TARGET, tgt_rig)
r.assign_ik_rig_to_all_ops(S.SOURCE, src_rig)
r.assign_ik_rig_to_all_ops(S.TARGET, tgt_rig)
r.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
tc = unreal.IKRigController.get_controller(tgt_rig)
for ch in [str(x.get_editor_property("chain_name")) for x in tc.get_retarget_chains()]:
    log("  map %s <- %s" % (ch, r.get_source_chain(ch)))
r.auto_align_all_bones(S.TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN)
log("ops %s" % [str(r.get_op_name(i)) for i in range(r.get_num_retarget_ops())])
eal.save_asset(rtg.get_path_name())

if eal.does_asset_exist(OUT + "/" + OUT_NAME):
    eal.delete_asset(OUT + "/" + OUT_NAME)
data = unreal.AssetRegistryHelpers.get_asset_registry().get_asset_by_object_path(src_anim.get_path_name())
res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([data], src_mesh, tgt_mesh, rtg, "", "", "", "", OUT, False, False, True)
anim = None
for ad in res:
    obj = ad.get_asset()
    if isinstance(obj, unreal.AnimSequence):
        anim = obj
    else:
        eal.save_asset(obj.get_path_name())
if anim is None:
    log("NO OUTPUT")
    raise SystemExit(1)
if anim.get_path_name().split(".")[0] != OUT + "/" + OUT_NAME:
    eal.rename_asset(anim.get_path_name(), OUT + "/" + OUT_NAME)
    anim = unreal.load_asset(OUT + "/" + OUT_NAME)
anim.set_editor_property("enable_root_motion", False)
unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
eal.save_asset(anim.get_path_name())
length = unreal.AnimationLibrary.get_sequence_length(anim)
frames = unreal.AnimationLibrary.get_num_frames(anim)
log("retargeted %s: %.3f s, %d frames" % (anim.get_path_name(), length, frames))


def p(pose, bone):
    t = X.get_bone_pose(pose, bone, W).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


for label, clip in (("manny", src_anim), ("ryu", anim)):
    n = unreal.AnimationLibrary.get_num_frames(clip)
    ln = unreal.AnimationLibrary.get_sequence_length(clip)
    for f in list(range(0, n, 4)) + [n - 1]:
        t = min(ln, f * ln / max(1, n - 1))
        pose = X.get_anim_pose_at_time(clip, t, opts)
        log("%s f%3d t%.3f root %s pelvis %s head %s footL %s footR %s" % (
            label, f, t, p(pose, "root"), p(pose, "pelvis"), p(pose, "head"), p(pose, "foot_l"), p(pose, "foot_r")))
log("DONE")
