"""Clips for the title film's passengers (2026-11-25): Grandma strolling the deck at her ease, RyuPerf ("무대 류")
flustered - from the 3D Platformer bundle's UE5 mannequin set, retargeted through IK_PlatformerManny onto IK_Grandma /
IK_RyuPerf (RTG_PlatformerManny_to_<Id>, made here if missing) into /Game/EFP/Anims/<Id>, same names. Each is root-locked
(force_root_lock, no root motion): the film moves them along the deck itself.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_title_clips.py" -unattended -nosplash -nullrhi

Writes Saved/retarget_title_clips.log (each clip's length and where the pelvis and feet are, start / middle).
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "retarget_title_clips.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


PB = "/Game/3DPlatformerGameBundle"
SRC_MESH = PB + "/Demo/ThirdPersonAssets/Characters/Mannequins/Meshes/Manny_Simple_SK"
MANNY = PB + "/Demo/ThirdPersonAssets/Characters/Mannequins/Animations/"
BUNDLE = PB + "/Animations/"
CLIPS = [MANNY + "Walk_InPlace_Anim", MANNY + "Run_Fwd_Anim"] + [BUNDLE + n for n in (
    "Grind_Rail_Anim", "Fall_Loop_B_Anim", "Quick_Land_Recov_Anim", "Miss_Target_Hit_Anim", "On_Air_Anim")]
RIGS = "/Game/EFP/Anims/Rigs"
CHARS = {"Grandma": "/Game/EFP/Characters/Grandma/SK_Grandma", "RyuPerf": "/Game/EFP/Characters/RyuPerf/SK_RyuPerf"}

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()

src_mesh = unreal.load_asset(SRC_MESH)
src_rig = unreal.load_asset(RIGS + "/IK_PlatformerManny")


def retargeter(char):
    path = RIGS + "/RTG_PlatformerManny_to_" + char
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    rtg = tools.create_asset("RTG_PlatformerManny_to_" + char, RIGS, unreal.IKRetargeter, unreal.IKRetargetFactory())
    tgt_rig = unreal.load_asset(RIGS + "/IK_" + char)
    r = unreal.IKRetargeterController.get_controller(rtg)
    r.remove_all_ops()
    r.add_default_ops()
    r.set_ik_rig(S.SOURCE, src_rig)
    r.set_ik_rig(S.TARGET, tgt_rig)
    r.assign_ik_rig_to_all_ops(S.SOURCE, src_rig)
    r.assign_ik_rig_to_all_ops(S.TARGET, tgt_rig)
    r.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    r.auto_align_all_bones(S.TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN)
    eal.save_asset(rtg.get_path_name())
    log("made %s" % path)
    return rtg


def p(pose, bone):
    t = X.get_bone_pose(pose, bone, W).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


for char, mesh_path in CHARS.items():
    tgt_mesh = unreal.load_asset(mesh_path)
    rtg = retargeter(char)
    out = "/Game/EFP/Anims/" + char
    log("== %s" % char)
    for src in CLIPS:
        name = src.split("/")[-1]
        data = reg.get_asset_by_object_path(src + "." + name)
        if not data.is_valid():
            log("  %s: NO SOURCE" % name)
            continue
        if eal.does_asset_exist(out + "/" + name):
            eal.delete_asset(out + "/" + name)
        res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([data], src_mesh, tgt_mesh, rtg, "", "", "", "", out, False, False, True)
        anim = None
        for ad in res:
            obj = ad.get_asset()
            if isinstance(obj, unreal.AnimSequence):
                anim = obj
            else:
                eal.save_asset(obj.get_path_name())
        if anim is None:
            log("  %s: NO OUTPUT" % name)
            continue
        if anim.get_path_name().split(".")[0] != out + "/" + name:
            eal.rename_asset(anim.get_path_name(), out + "/" + name)
            anim = unreal.load_asset(out + "/" + name)
        anim.set_editor_property("enable_root_motion", False)
        anim.set_editor_property("force_root_lock", True)
        anim.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.REF_POSE)
        unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
        eal.save_asset(anim.get_path_name())
        ln = unreal.AnimationLibrary.get_sequence_length(anim)
        rows = []
        for k in (0.0, 0.5):
            pose = X.get_anim_pose_at_time(anim, ln * k, opts)
            rows.append("t%.1f pelvis %s footL %s footR %s" % (k, p(pose, "pelvis"), p(pose, "foot_l"), p(pose, "foot_r")))
        log("  %s %.2fs | %s" % (name, ln, " | ".join(rows)))
log("DONE")
