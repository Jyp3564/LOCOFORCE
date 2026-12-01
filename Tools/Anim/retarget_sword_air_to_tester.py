"""The katana's airborne clips: Sword_Animations (Fab pack in the user's NobleThief project, UE4 mannequin) retargeted
onto the Tester (the user, 2026-11-24: the air dodge looped in flight, Air_To_Floor_01 start / loop for the charge, its
end when the charge runs into something, Air combo 06's last swing for a cut made in the air).

Copied from NobleThief into the same /Game paths (/Game/Assets/Animation/Sword_Animations: the air attacks, the forward
combat air dodge, and Demo/Mannequin_UE4/Character - the UE4 mannequin mesh, skeleton, physics asset and materials).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_sword_air_to_tester.py" -unattended -nosplash -nullrhi

Writes /Game/EFP/Anims/Trooper/AS_Trooper_Air* (root held at the origin: the game moves the trooper, not the clip) and
Saved/retarget_sword_air.log.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import posekit  # noqa: E402

LOG = unreal.Paths.project_saved_dir() + "retarget_sword_air.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


PACK = "/Game/Assets/Animation/Sword_Animations"
SRC_MESH = PACK + "/Demo/Mannequin_UE4/Character/Mesh/SK_Mannequin"
SEQ = PACK + "/Animations/Sequence1"
# name: (source, travel). The pack carries travel in the pelvis. "pin" holds the pelvis over its first frame's spot
# across the ground plane (the one-shots); "detrend" takes out only its steady drift start to end, so a loop keeps its
# sway (the idle, the run; "none" keeps it all: the power charge steps into its stance, start into loop - the user, 2026-11-24: the katana's idle, charge-up and run too).
CLIPS = {
    "AS_Trooper_AirDodge": (SEQ + "/06_Dodge/04_Dodge_Air_Combat/Dodge_Air_Combat_F_Seq", "pin"),
    "AS_Trooper_AirStrikeStart": (SEQ + "/02_Attack/08_Attack_Air_to_Floor_01/Attack_Air_To_Floor_Start_01_Seq", "pin"),
    "AS_Trooper_AirStrikeLoop": (SEQ + "/02_Attack/08_Attack_Air_to_Floor_01/Attack_Air_To_Floor_Loop_01_Seq", "pin"),
    "AS_Trooper_AirStrikeEnd": (SEQ + "/02_Attack/08_Attack_Air_to_Floor_01/Attack_Air_To_Floor_End_01_Seq", "pin"),
    "AS_Trooper_AirCombo": (SEQ + "/02_Attack/06_Combo_Attack_Air_06/Combo_Attack_Air_06_04_Seq", "pin"),
    "AS_Trooper_SwordIdle": (SEQ + "/01_Idle/Idle_Combat_Seq", "detrend"),
    "AS_Trooper_SwordChargeStart": (SEQ + "/02_Attack/16_Power_Attack/Power_Attack_Start_Seq", "none"),
    "AS_Trooper_SwordChargeLoop": (SEQ + "/02_Attack/16_Power_Attack/Power_Attack_Loop_Seq", "none"),
    "AS_Trooper_SwordRun": (SEQ + "/04_Run/02_Run_Combat/11_Run_Fast_Combat/Run_Fast_Combat_Loop_Seq", "detrend"),
}
# -- only=AS_Trooper_SwordIdle,... after the script path retargets just those (the rest are left as they are)
ONLY = [a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("only=")]
if ONLY:
    ONLY = ONLY[0].split(",")
    CLIPS = {k: v for k, v in CLIPS.items() if k in ONLY}
TGT_MESH = "/Game/NobleThief/Characters/Tester/SK_Tester"
TGT_RIG = "/Game/NobleThief/Characters/Tester/IK_Tester"
RIGS = "/Game/EFP/Anims/Rigs"
OUT = "/Game/EFP/Anims/Trooper"
FPS = 30

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
L = unreal.AnimPoseSpaces.LOCAL
opts = unreal.AnimPoseEvaluationOptions()


def fresh(folder, name, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)


reg.scan_paths_synchronous([PACK], True)
src_mesh = unreal.load_asset(SRC_MESH)
tgt_mesh = unreal.load_asset(TGT_MESH)
tgt_rig = unreal.load_asset(TGT_RIG)
log("source %s | target %s | target rig %s" % (src_mesh, tgt_mesh, tgt_rig))

src_rig = fresh(RIGS, "IK_SwordAnims_UE4", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
c = unreal.IKRigController.get_controller(src_rig)
c.set_skeletal_mesh(src_mesh)
for ch in [str(x.get_editor_property("chain_name")) for x in c.get_retarget_chains()]:
    c.remove_retarget_chain(ch)
c.apply_auto_generated_retarget_definition()
log("source rig root %s, %d chains" % (c.get_retarget_root(), len(c.get_retarget_chains())))
eal.save_asset(src_rig.get_path_name())

rtg = fresh(RIGS, "RTG_SwordAnims_UE4_to_Tester", unreal.IKRetargeter, unreal.IKRetargetFactory())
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


def p(pose, bone):
    t = X.get_bone_pose(pose, bone, W).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


for name, (src, mode) in CLIPS.items():
    data = reg.get_asset_by_object_path(src + "." + src.split("/")[-1])
    log("%s <- %s (valid %s)" % (name, src, data.is_valid()))
    if not data.is_valid():
        continue
    if eal.does_asset_exist(OUT + "/" + name):
        eal.delete_asset(OUT + "/" + name)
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
        log("  NO OUTPUT")
        continue
    eal.rename_asset(anim.get_path_name(), OUT + "/" + name)
    anim = unreal.load_asset(OUT + "/" + name)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
    eal.save_asset(anim.get_path_name())

    # Any travel is taken out: the game moves the trooper (the clip plays in place). The pack carries it in the pelvis,
    # not the root (the dodge goes 4.4 m forward, the air combo's swing 1.4 m): the root is held at the origin and the
    # pelvis kept over its first frame's spot across the ground plane (its height, the bob and the crouch, stays).
    length = unreal.AnimationLibrary.get_sequence_length(anim)
    travel = X.get_bone_pose(X.get_anim_pose_at_time(anim, length, opts), "pelvis", L).translation
    n = max(1, int(round(length * FPS)))
    bones = [str(b) for b in X.get_bone_names(X.get_anim_pose_at_time(anim, 0.0, opts))]
    frames = []
    first = X.get_bone_pose(X.get_anim_pose_at_time(anim, 0.0, opts), "pelvis", L).translation
    last = X.get_bone_pose(X.get_anim_pose_at_time(anim, length, opts), "pelvis", L).translation
    for i in range(n + 1):
        k = i / float(n)
        pose = X.get_anim_pose_at_time(anim, length * k, opts)
        pose = X.set_bone_pose(pose, unreal.Transform(), "root", L)
        pelvis = X.get_bone_pose(pose, "pelvis", L)
        t = pelvis.translation
        if mode == "none":
            pass
        elif mode == "pin":
            pelvis.translation = unreal.Vector(first.x, first.y, t.z)
        else:
            pelvis.translation = unreal.Vector(t.x - (last.x - first.x) * k, t.y - (last.y - first.y) * k, t.z)
        pose = X.set_bone_pose(pose, pelvis, "pelvis", L)
        frames.append(posekit.locals_of(pose, bones))
    skeleton = anim.get_editor_property("skeleton")
    posekit.write_clip(OUT, name, skeleton, frames, bones, FPS, "Sword_Animations " + src.split("/")[-1] + " in place")
    anim = unreal.load_asset(OUT + "/" + name)
    anim.set_editor_property("enable_root_motion", False)
    eal.save_asset(anim.get_path_name())
    length = unreal.AnimationLibrary.get_sequence_length(anim)
    log("  %.2fs %d frames, pelvis end (%.0f, %.0f, %.0f) cm before pinning" % (
        length, unreal.AnimationLibrary.get_num_frames(anim), travel.x, travel.y, travel.z))
    for k in (0.0, 0.25, 0.5, 0.75, 1.0):
        pose = X.get_anim_pose_at_time(anim, length * k, opts)
        log("    t%.2f pelvis %s head %s footL %s footR %s handR %s" % (
            k, p(pose, "pelvis"), p(pose, "head"), p(pose, "foot_l"), p(pose, "foot_r"), p(pose, "hand_r")))
log("DONE")
