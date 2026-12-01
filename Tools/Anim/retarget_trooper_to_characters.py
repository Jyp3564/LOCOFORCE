"""The trooper's clips on the other playable characters (the character select, 2026-11-24): every clip the game plays
(AEFPPlayer::LoadClips) is retargeted from the Tester (/Game/EFP/Anims/Trooper) onto each character, same name, into
/Game/EFP/Anims/<Character>; and each character's skeleton gets a KatanaGrip socket holding the sword the way the
user set it on the Tester (their hand-set socket, read, never changed): the sword is kept where it sits in the
Tester's fist frame (index-to-pinky knuckle line, hand-to-middle-knuckle) in the katana stance, scaled to the hand.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_trooper_to_characters.py [only=Ryu,Grandma] [clips=A,B] [regrip]" -unattended -nosplash -nullrhi

An existing KatanaGrip socket on a character is kept unless "regrip" is given (the user may have set it by hand).
Writes Saved/retarget_characters.log.
"""
import math
import os
import sys

import unreal

LOG = unreal.Paths.project_saved_dir() + "retarget_characters.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


SRC_MESH = "/Game/NobleThief/Characters/Tester/SK_Tester"
SRC_RIG = "/Game/NobleThief/Characters/Tester/IK_Tester"
SRC_ANIMS = "/Game/EFP/Anims/Trooper"
RIGS = "/Game/EFP/Anims/Rigs"
# folder name (= EFPAssets character id) -> skeletal mesh
CHARS = {
    "Ryu": "/Game/KPOP_RYU/Mesh/SK_RYU_CASUAL_01",
    "Grandma": "/Game/EFP/Characters/Grandma/SK_Grandma",
    "RyuPerf": "/Game/EFP/Characters/RyuPerf/SK_RyuPerf",
}
# NOTE (2026-11-24): the user had the Tester and /Game/EFP/Anims/Trooper deleted, so this script has no source any
# more; a new character would need another source (e.g. one of the characters above, with its own IK rig).
# what AEFPPlayer::LoadClips loads
CLIPS = [
    "M_Idle_Anim", "AS_Trooper_IdleKick", "AS_Trooper_IdleKatana", "Jump_Anim", "Sprint_Anim", "Spin_Anim",
    "Dive_Forward_A_Anim", "Dive_Downward_A_Anim", "Dive_Upward_A_Anim", "AS_Trooper_KickStart", "AS_Trooper_KickHold",
    "Fall_Loop_A_Anim", "Hit_Anim", "Land_Recovery_1A_Anim", "AS_Trooper_Charge", "GASP_Sprint_Loop_F",
    "Dash_Forward_A_Anim", "Dash_Start__Forward_Anim", "AS_Trooper_Slash", "AS_Trooper_AirDodge",
    "AS_Trooper_AirStrikeStart", "AS_Trooper_AirStrikeLoop", "AS_Trooper_AirStrikeEnd", "AS_Trooper_AirCombo",
    "AS_Trooper_SwordIdle", "AS_Trooper_SwordChargeStart", "AS_Trooper_SwordChargeLoop", "AS_Trooper_SwordRun",
]
GRIP = "KatanaGrip"
STANCE = "AS_Trooper_IdleKatana"

for a in sys.argv[1:]:
    if a.startswith("only="):
        keep = a.split("=", 1)[1].split(",")
        CHARS = {k: v for k, v in CHARS.items() if k in keep}
    if a.startswith("clips="):
        CLIPS = a.split("=", 1)[1].split(",")
REGRIP = "regrip" in sys.argv[1:]
NOGRIP = "nogrip" in sys.argv[1:]  # clips only
GRIPONLY = "griponly" in sys.argv[1:]  # sockets only (the clips are there)

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
M = unreal.MathLibrary
opts = unreal.AnimPoseEvaluationOptions()


def fresh(folder, name, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)


def at(pose, bone):
    return X.get_bone_pose(pose, bone, W)


def fist_frame(pose):
    """The hand's own frame from its bones: X along the knuckles (pinky -> index), Z toward the middle knuckle."""
    hand = at(pose, "hand_r").translation
    index = at(pose, "index_01_r").translation
    pinky = at(pose, "pinky_01_r").translation
    middle = at(pose, "middle_01_r").translation
    rot = M.make_rot_from_xz(index - pinky, middle - hand)
    return unreal.Transform(hand, rot, unreal.Vector(1, 1, 1)), (middle - hand).length()


def pos(pose, bone):
    t = at(pose, bone).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


src_mesh = unreal.load_asset(SRC_MESH)
src_rig = unreal.load_asset(SRC_RIG)
src_sock = src_mesh.find_socket(GRIP)
log("source %s rig %s grip %s" % (src_mesh, src_rig, src_sock))
tester_stance = X.get_anim_pose_at_time(unreal.load_asset(SRC_ANIMS + "/" + STANCE), 0.0, opts)
src_frame, src_hand_len = fist_frame(tester_stance)


def kick_feet(folder, label):
    """Where the kicking foot is in the held kick pose (EFPTuning KickPoseFoot is the Tester's sole there)."""
    k = unreal.load_asset(folder + "/AS_Trooper_KickHold")
    if not k:
        return
    for t in (0.0, 0.25):
        p = X.get_anim_pose_at_time(k, t, opts)
        log("  kick %s t%.2f foot_r %s ball_r %s calf_r %s thigh_r %s" % (label, t, pos(p, "foot_r"), pos(p, "ball_r"), pos(p, "calf_r"), pos(p, "thigh_r")))


kick_feet(SRC_ANIMS, "Tester")
if src_sock:
    sock_tf = unreal.Transform(src_sock.get_editor_property("relative_location"),
                               src_sock.get_editor_property("relative_rotation"), unreal.Vector(1, 1, 1))
    sword_cs = M.compose_transforms(sock_tf, at(tester_stance, "hand_r"))
    sword_in_fist = M.make_relative_transform(sword_cs, src_frame)
    log("tester grip on hand_r %s / %s; in the fist frame %s" % (
        src_sock.get_editor_property("relative_location"), src_sock.get_editor_property("relative_rotation"),
        sword_in_fist.translation))

for char, mesh_path in CHARS.items():
    log("== %s (%s)" % (char, mesh_path))
    tgt_mesh = unreal.load_asset(mesh_path)
    if not tgt_mesh:
        log("  NO MESH")
        continue
    rig = fresh(RIGS, "IK_" + char, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    c = unreal.IKRigController.get_controller(rig)
    c.set_skeletal_mesh(tgt_mesh)
    for ch in [str(x.get_editor_property("chain_name")) for x in c.get_retarget_chains()]:
        c.remove_retarget_chain(ch)
    c.apply_auto_generated_retarget_definition()
    chains = [str(x.get_editor_property("chain_name")) for x in c.get_retarget_chains()]
    log("  rig root %s, %d chains: %s" % (c.get_retarget_root(), len(chains), ", ".join(chains)))
    eal.save_asset(rig.get_path_name())

    rtg = fresh(RIGS, "RTG_Tester_to_" + char, unreal.IKRetargeter, unreal.IKRetargetFactory())
    r = unreal.IKRetargeterController.get_controller(rtg)
    r.remove_all_ops()
    r.add_default_ops()
    r.set_ik_rig(S.SOURCE, src_rig)
    r.set_ik_rig(S.TARGET, rig)
    r.assign_ik_rig_to_all_ops(S.SOURCE, src_rig)
    r.assign_ik_rig_to_all_ops(S.TARGET, rig)
    r.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    for ch in chains:  # the Tester has no metacarpal chains: leave them in their reference pose
        if ch.endswith("Metacarpal"):
            r.set_source_chain("", ch)
    for ch in chains:
        log("    map %s <- %s" % (ch, r.get_source_chain(ch)))
    r.auto_align_all_bones(S.TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN)
    eal.save_asset(rtg.get_path_name())

    out = "/Game/EFP/Anims/" + char
    for name in ([] if GRIPONLY else CLIPS):
        src = SRC_ANIMS + "/" + name
        data = reg.get_asset_by_object_path(src + "." + name)
        if not data.is_valid():
            log("  %s: NO SOURCE" % name)
            continue
        if eal.does_asset_exist(out + "/" + name):
            eal.delete_asset(out + "/" + name)
        res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
            [data], src_mesh, tgt_mesh, rtg, "", "", "", "", out, False, False, True)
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
        unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
        eal.save_asset(anim.get_path_name())
        p = X.get_anim_pose_at_time(anim, 0.0, opts)
        log("  %-28s %.2fs  pelvis %s head %s footL %s footR %s handR %s" % (
            name, unreal.AnimationLibrary.get_sequence_length(anim), pos(p, "pelvis"), pos(p, "head"), pos(p, "foot_l"),
            pos(p, "foot_r"), pos(p, "hand_r")))

    # the sword in this character's fist, where it sits in the Tester's
    if NOGRIP:
        continue
    kick_feet(out, char)
    if not src_sock:
        log("  (no Tester grip socket: the game works the grip out of the hand)")
        continue
    have = tgt_mesh.find_socket(GRIP)
    if have and not REGRIP:
        log("  %s kept: %s / %s" % (GRIP, have.get_editor_property("relative_location"), have.get_editor_property("relative_rotation")))
        continue
    stance = unreal.load_asset(out + "/" + STANCE)
    if not stance:
        log("  no stance clip for the grip")
        continue
    sp = X.get_anim_pose_at_time(stance, 0.0, opts)
    frame, hand_len = fist_frame(sp)
    rel = unreal.Transform(sword_in_fist.translation * (hand_len / max(1e-3, src_hand_len)), sword_in_fist.rotation.rotator(),
                           unreal.Vector(1, 1, 1))
    sword = M.compose_transforms(rel, frame)
    local = M.make_relative_transform(sword, at(sp, "hand_r"))
    skel = tgt_mesh.get_editor_property("skeleton")
    # (SkeletalMeshSocket's name is read-only to Python: the game module's helper makes it)
    ok = unreal.EFPEditorTools.set_skeleton_socket(skel, GRIP, "hand_r", local.translation, local.rotation.rotator(), True,
                                                  unreal.load_asset("/Game/EFP/Weapons/Katana/SM_Katana"))
    log("  set_skeleton_socket: %s" % ok)
    eal.save_asset(skel.get_path_name())
    tgt_mesh = unreal.load_asset(mesh_path)
    got = tgt_mesh.find_socket(GRIP)
    log("  %s set: %s / %s (hand %.1f cm vs Tester %.1f)" % (GRIP, local.translation, local.rotation.rotator(),
                                                            hand_len, src_hand_len))
    log("  socket back: %s" % (got.get_editor_property("relative_location") if got else "MISSING"))
log("DONE")
