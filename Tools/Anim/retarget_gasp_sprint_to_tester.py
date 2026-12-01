"""The trooper's run: Game Animation Sample's forward sprint loop (user project 'GameAnimationSample', UEFN mannequin)
retargeted onto the Tester (the user, 11-18: take the run from GameAnimationSample).

Copied from GameAnimationSample into the same /Game paths (only what retargeting needs - its footstep-sound notifies and
the mesh's post-process ABP are left behind):
  /Game/Characters/UEFN_Mannequin/Animations/Sprint/M_Neutral_Sprint_Loop_F
  /Game/Characters/UEFN_Mannequin/Meshes/{SKM_UEFN_Mannequin, SK_UEFN_Mannequin, Character_LodSettings}
  /Game/Characters/UEFN_Mannequin/Rigs/{PA_UEFN_Mannequin, PM_UEFN_Mannequin}
  /Game/Characters/UEFN_Mannequin/{Materials/M_UEFN_Mannequin, Textures/T_UEFN_Mannequin_D, _N}
  /Game/Misc/SandboxAnimCurveCompressionSettings

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_gasp_sprint_to_tester.py" -unattended -nosplash -nullrhi

Writes /Game/EFP/Anims/Trooper/GASP_Sprint_Loop_F (root locked: the trooper is moved by the game, not the clip) and
Saved/retarget_gasp.log.
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "retarget_gasp.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


SRC_MESH = "/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin"
SRC_CLIP = "/Game/Characters/UEFN_Mannequin/Animations/Sprint/M_Neutral_Sprint_Loop_F"
TGT_MESH = "/Game/NobleThief/Characters/Tester/SK_Tester"
TGT_RIG = "/Game/NobleThief/Characters/Tester/IK_Tester"
RIGS = "/Game/EFP/Anims/Rigs"
OUT = "/Game/EFP/Anims/Trooper"
NAME = "GASP_Sprint_Loop_F"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget


def fresh(folder, name, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)


src_mesh = unreal.load_asset(SRC_MESH)
tgt_mesh = unreal.load_asset(TGT_MESH)
tgt_rig = unreal.load_asset(TGT_RIG)
log("source %s | target %s | target rig %s" % (src_mesh, tgt_mesh, tgt_rig))

src_rig = fresh(RIGS, "IK_GASP_UEFN", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
c = unreal.IKRigController.get_controller(src_rig)
c.set_skeletal_mesh(src_mesh)
for ch in [str(x.get_editor_property("chain_name")) for x in c.get_retarget_chains()]:
    c.remove_retarget_chain(ch)
c.apply_auto_generated_retarget_definition()
log("source rig root %s, %d chains" % (c.get_retarget_root(), len(c.get_retarget_chains())))
eal.save_asset(src_rig.get_path_name())

rtg = fresh(RIGS, "RTG_GASP_UEFN_to_Tester", unreal.IKRetargeter, unreal.IKRetargetFactory())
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
    if ch.endswith("Metacarpal"):
        r.set_source_chain("", ch)
for ch in [str(x.get_editor_property("chain_name")) for x in tc.get_retarget_chains()]:
    log("  map %s <- %s" % (ch, r.get_source_chain(ch)))
r.auto_align_all_bones(S.TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN)
eal.save_asset(rtg.get_path_name())

data = reg.get_asset_by_object_path(SRC_CLIP + "." + SRC_CLIP.split("/")[-1])
log("source clip valid: %s" % data.is_valid())
if eal.does_asset_exist(OUT + "/" + NAME):
    eal.delete_asset(OUT + "/" + NAME)
res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
    [data], src_mesh, tgt_mesh, rtg, "", "", "", "", OUT, False, False, True)
anim = None
for ad in res:
    obj = ad.get_asset()
    if isinstance(obj, unreal.AnimSequence):
        anim = obj
    else:
        eal.save_asset(obj.get_path_name())
if anim is None:
    log("NO OUTPUT")
    raise SystemExit
eal.rename_asset(anim.get_path_name(), OUT + "/" + NAME)
anim = unreal.load_asset(OUT + "/" + NAME)
unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
eal.save_asset(anim.get_path_name())

X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()

# The sample's loops carry their travel in the root bone (about 7.5 m/s forward; the pelvis stays over it). The game
# moves the trooper itself, so the root is held at the origin and the run plays in place.
import os, sys  # noqa: E401
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import posekit  # noqa: E402

FPS = 30
L = unreal.AnimPoseSpaces.LOCAL
length = unreal.AnimationLibrary.get_sequence_length(anim)
travel = X.get_bone_pose(X.get_anim_pose_at_time(anim, length, opts), "root", L).translation
n = int(round(length * FPS))
bones = [str(b) for b in X.get_bone_names(X.get_anim_pose_at_time(anim, 0.0, opts))]
frames = []
for i in range(n + 1):
    pose = X.get_anim_pose_at_time(anim, length * i / float(n), opts)
    pose = X.set_bone_pose(pose, unreal.Transform(), "root", L)
    frames.append(posekit.locals_of(pose, bones))
skeleton = anim.get_editor_property("skeleton")
posekit.write_clip(OUT, NAME, skeleton, frames, bones, FPS, "GASP sprint in place")
anim = unreal.load_asset(OUT + "/" + NAME)
anim.set_editor_property("enable_root_motion", False)
eal.save_asset(anim.get_path_name())
log("root travel taken out: (%.0f, %.0f) cm over %.2f s" % (travel.x, travel.y, length))


def p(pose, bone):
    t = X.get_bone_pose(pose, bone, W).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


length = unreal.AnimationLibrary.get_sequence_length(anim)
log("%s %.2fs %d frames" % (anim.get_path_name(), length, unreal.AnimationLibrary.get_num_frames(anim)))
for k in (0.0, 0.25, 0.5, 0.75):
    pose = X.get_anim_pose_at_time(anim, length * k, opts)
    log("  t%.2f root %s pelvis %s head %s footL %s footR %s handL %s handR %s" % (
        k, p(pose, "root"), p(pose, "pelvis"), p(pose, "head"), p(pose, "foot_l"), p(pose, "foot_r"), p(pose, "hand_l"), p(pose, "hand_r")))
log("DONE")
