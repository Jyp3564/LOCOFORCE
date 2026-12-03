"""Probe (2026-12-03): the ActorCore Sample Motions' rig and sitting clips, retargeted onto RyuPerf ("Lina") through
the pack's Dummy_Female_IKRig and our IK_RyuPerf, into /Game/EFP/Anims/RyuPerf/ActorCore (scratch folder). Logs both
rigs' chains and, through each clip, where her pelvis, knees and ankles are - to see which leg crosses over which.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_actorcore_probe.py" -unattended -nosplash -nullrhi
Writes Saved/actorcore_probe.log.
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "actorcore_probe.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


AC = "/Game/ActorCore_Sample_Motions"
SRC_MESH = AC + "/Dummy_Female/Dummy_Female"
SRC_RIG = AC + "/Dummy_Female/Dummy_Female_IKRig"
CLIPS = [AC + "/Idle_walk_sit_Female_Motion/Female_Sit_talk_Anim", AC + "/Idle_walk_sit_Female_Motion/Female_Stand_to_sit_Anim",
         AC + "/Idle_walk_sit_Male_Motion/Male_Sit_talk_Anim"]
RIGS = "/Game/EFP/Anims/Rigs"
TGT_MESH = "/Game/EFP/Characters/RyuPerf/SK_RyuPerf"
OUT = "/Game/EFP/Anims/RyuPerf/ActorCore"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()


def chains(rig):
    c = unreal.IKRigController.get_controller(rig)
    rows = []
    for ch in c.get_retarget_chains():
        rows.append("%s:%s..%s" % (ch.get_editor_property("chain_name"), ch.get_editor_property("start_bone").get_editor_property("bone_name"),
                                   ch.get_editor_property("end_bone").get_editor_property("bone_name")))
    return "pelvis=%s | %s" % (c.get_retarget_root(), "  ".join(rows))


src_mesh = unreal.load_asset(SRC_MESH)
src_rig = unreal.load_asset(SRC_RIG)
tgt_rig = unreal.load_asset(RIGS + "/IK_RyuPerf")
tgt_mesh = unreal.load_asset(TGT_MESH)
log("src rig " + chains(src_rig))
log("tgt rig " + chains(tgt_rig))

path = RIGS + "/RTG_ActorCoreFemale_to_RyuPerf"
if eal.does_asset_exist(path):
    eal.delete_asset(path)
rtg = tools.create_asset("RTG_ActorCoreFemale_to_RyuPerf", RIGS, unreal.IKRetargeter, unreal.IKRetargetFactory())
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


def p(pose, bone):
    try:
        t = X.get_bone_pose(pose, bone, W).translation
    except Exception:
        return "?"
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


src_bones = None
for src in CLIPS:
    name = src.split("/")[-1]
    data = reg.get_asset_by_object_path(src + "." + name)
    if not data.is_valid():
        log("%s: NO SOURCE" % name)
        continue
    sanim = data.get_asset()
    sln = unreal.AnimationLibrary.get_sequence_length(sanim)
    spose = X.get_anim_pose_at_time(sanim, 0.0, opts)
    names = [str(n) for n in X.get_bone_names(spose)]
    if src_bones is None:
        src_bones = names
        log("src bones: " + " ".join(names))

    def find(*keys):
        for n in names:
            ln = n.lower()
            if all(k in ln for k in keys):
                return n
        return None
    sb = {k: find(*v) for k, v in {"pelvis": ("pelvis",), "kl": ("l_", "calf") if find("l_", "calf") else ("calf", "l"),
                                     "kr": ("r_", "calf") if find("r_", "calf") else ("calf", "r"), "al": ("l_", "foot"), "ar": ("r_", "foot")}.items()}
    log("== %s %.2fs (%d frames) src bones %s" % (name, sln, unreal.AnimationLibrary.get_num_frames(sanim), sb))
    for k in range(0, 9):
        t = sln * k / 8.0
        sp = X.get_anim_pose_at_time(sanim, t, opts)
        log("  src t%.2f pelvis %s kneeL %s kneeR %s footL %s footR %s" % (t, p(sp, sb["pelvis"]), p(sp, sb["kl"]), p(sp, sb["kr"]), p(sp, sb["al"]), p(sp, sb["ar"])))
    if "Male_" in name:
        continue
    if eal.does_asset_exist(OUT + "/" + name):
        eal.delete_asset(OUT + "/" + name)
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([data], src_mesh, tgt_mesh, rtg, "", "", "", "", OUT, False, False, True)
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
    eal.save_asset(anim.get_path_name())
    ln = unreal.AnimationLibrary.get_sequence_length(anim)
    log("  -> %s %.2fs" % (anim.get_path_name(), ln))
    for k in range(0, 9):
        t = ln * k / 8.0
        tp = X.get_anim_pose_at_time(anim, t, opts)
        log("  tgt t%.2f pelvis %s kneeL %s kneeR %s footL %s footR %s handL %s handR %s" % (t, p(tp, "pelvis"), p(tp, "calf_l"), p(tp, "calf_r"),
            p(tp, "foot_l"), p(tp, "foot_r"), p(tp, "hand_l"), p(tp, "hand_r")))
log("DONE")
