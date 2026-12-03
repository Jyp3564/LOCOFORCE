"""Lina's (RyuPerf's) seated clips on the character select, from the ActorCore Sample Motions (2026-12-03, the user:
"Lina의 캐릭터 고를 때 나오는 애니메이션 수정할 것 앉아서 다리 꼬아서 대기하는걸로. 선택될 때도 다른 다리 꼬은 걸로 변경").

  AS_Sit_Idle  ActorCore's Female_Sit_talk_Anim retargeted (RTG_ActorCoreFemale_to_RyuPerf, made by
               retarget_actorcore_probe.py): sitting with the right leg crossed over the left, talking with her hands.
  AS_Sit_Show  the same mirrored: the left leg crossed over the right (picked; the select's crossfade swaps the legs).
               Everything under the head (hair, face) keeps the idle's own local pose: mirrored, the hair moved.

The pack's chair is about 9 cm higher than the coach's armchair: she is lowered onto our cushion (her pelvis where
make_seat_clips.py's sitters put it) and the planted foot is held on the floor by two-bone IK. Overwrites the
keyframed RyuPerf clips of make_seat_clips.py (that script no longer makes hers).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_lina_sit_clips.py" -unattended -nosplash -nullrhi
Writes Saved/lina_sit_clips.log.
"""
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from posekit import *  # noqa: E402,F403

SEAT = 44.0      # = make_seat_clips.py
HIP_OVER = 9.0
FPS = 30
SRC = "/Game/EFP/Anims/RyuPerf/ActorCore/Female_Sit_talk_Anim"
DIR = "/Game/EFP/Anims/RyuPerf"
LOG = unreal.Paths.project_saved_dir() + "lina_sit_clips.log"
out = open(LOG, "w", encoding="utf-8")


def log(s):
    out.write(str(s) + "\n")
    out.flush()


def mirror_name(b):
    for a, c in (("_l", "_r"), ("_r", "_l")):
        if b.endswith(a):
            return b[: -len(a)] + c
    for a, c in (("_l_", "_r_"), ("_r_", "_l_")):
        if a in b:
            return b.replace(a, c, 1)
    for a, c in (("l_", "r_"), ("r_", "l_")):
        if b.startswith(a):
            return c + b[len(a):]
    return b


def mq(q):   # a rotation seen in the mirror across her middle (the X = 0 plane: +X her left)
    return (q[0], -q[1], -q[2], q[3])


def qinv(q):
    return (-q[0], -q[1], -q[2], q[3])


def mp(p):
    return (-p[0], p[1], p[2])


def main():
    src = unreal.load_asset(SRC)
    skeleton = src.get_editor_property("skeleton")
    length = unreal.AnimationLibrary.get_sequence_length(src)
    n = int(round(length * FPS))
    first = X.get_anim_pose_at_time(src, 0.0, OPTS)
    bones = [str(b) for b in X.get_bone_names(first)]
    mirror = {b: (mirror_name(b) if mirror_name(b) in bones else b) for b in bones}
    log("%d bones; mirrored pairs %d; length %.2f s, %d frames" % (len(bones), sum(1 for b in bones if mirror[b] != b) // 2, length, n + 1))
    # Her hair (and face) stay as they are, only carried by the mirrored head: mirrored too, the hair's bones jumped to
    # the other side as she was picked (the user, 2026-12-03: "누르면 머리카락이 움직이냐...안움직이게 해")
    under_head = [b for b in bones if b != "head" and "head" in [str(x) for x in unreal.AnimationLibrary.find_bone_path_to_root(src, b)]]
    log("kept off the mirror (under the head): %d %s" % (len(under_head), under_head))

    # where her pelvis goes: as make_seat_clips.py's Sitter puts it (standing idle's pelvis-to-hip, hips HIP_OVER over the cushion)
    _, stand, _ = base_pose(DIR + "/M_Idle_Anim")
    pelvis_z = SEAT + HIP_OVER + (wpos(stand, "pelvis")[2] - wpos(stand, "thigh_l")[2])
    p0 = wpos(first, "pelvis")
    shift = (0.0 - p0[0], 0.0 - p0[1], pelvis_z - p0[2])
    log("pelvis at start %s -> (0, 0, %.1f): shift %s" % (p0, pelvis_z, shift))

    # the rest pose, for the mirror's per-bone correction
    try:
        ref = X.get_reference_pose(skeleton)
    except Exception:  # noqa: BLE001
        ref = None
    if ref is None:
        ref = X.get_anim_pose_at_time(unreal.load_asset(DIR + "/M_Idle_Anim"), 0.0, OPTS)
        log("no reference pose: correction from the idle's first frame")
    rq = {b: q_of(X.get_bone_pose(ref, b, W)) for b in bones}
    corr = {b: qmul(qinv(mq(rq[mirror[b]])), rq[b]) for b in bones}

    idle, show = [], []
    for i in range(n + 1):
        t = min(length, i / FPS)
        pose = X.get_anim_pose_at_time(src, t, OPTS)
        # the planted foot (the left: the right one is crossed over it), before lowering her
        planted, crossed = "l", "r"
        foot_at, foot_q = wpos(pose, "foot_" + planted), q_of(X.get_bone_pose(pose, "foot_" + planted, W))
        # the crossed leg keeps its knee and foot where they were (lowering it with her would sink it into the other thigh)
        cfoot_at, cfoot_q, cknee_at = wpos(pose, "foot_" + crossed), q_of(X.get_bone_pose(pose, "foot_" + crossed, W)), wpos(pose, "calf_" + crossed)
        pt = X.get_bone_pose(pose, "pelvis", W)
        pose = X.set_bone_pose(pose, tf_of(vadd(vec(pt.translation), shift), q_of(pt), pt.scale3d), "pelvis", W)
        target = (foot_at[0] + shift[0], foot_at[1] + shift[1], foot_at[2])
        pose = two_bone(pose, "thigh_" + planted, "calf_" + planted, "foot_" + planted, target, vadd(U, vmul(F, 0.6)))
        ft = X.get_bone_pose(pose, "foot_" + planted, W)
        pose = X.set_bone_pose(pose, tf_of(vec(ft.translation), foot_q, ft.scale3d), "foot_" + planted, W)
        ctarget = (cfoot_at[0] + shift[0], cfoot_at[1] + shift[1], cfoot_at[2])
        cknee = (cknee_at[0] + shift[0], cknee_at[1] + shift[1], cknee_at[2])
        pose = two_bone(pose, "thigh_" + crossed, "calf_" + crossed, "foot_" + crossed, ctarget, vsub(cknee, wpos(pose, "thigh_" + crossed)))
        ft = X.get_bone_pose(pose, "foot_" + crossed, W)
        pose = X.set_bone_pose(pose, tf_of(vec(ft.translation), cfoot_q, ft.scale3d), "foot_" + crossed, W)
        idle.append(locals_of(pose, bones))

        # the mirror: each bone takes its partner's place and turn, reflected
        world = {b: X.get_bone_pose(pose, b, W) for b in bones}
        m = pose
        for b in bones:
            o = world[mirror[b]]
            q = qmul(mq(q_of(o)), corr[b])
            m = X.set_bone_pose(m, tf_of(mp(vec(o.translation)), q, o.scale3d), b, W)
        mirrored = locals_of(m, bones)
        kept = locals_of(pose, under_head)
        for b in under_head:
            mirrored[b] = kept[b]
        show.append(mirrored)
        if i % 150 == 0:
            log("t%.2f idle pelvis %s footL %s footR %s kneeL %s kneeR %s | mirror footL %s footR %s" % (
                t, wpos(pose, "pelvis"), wpos(pose, "foot_l"), wpos(pose, "foot_r"), wpos(pose, "calf_l"), wpos(pose, "calf_r"),
                wpos(m, "foot_l"), wpos(m, "foot_r")))

    write_clip(DIR, "AS_Sit_Idle", skeleton, idle, bones, FPS, "EFP seat: Lina, right leg crossed (ActorCore Female_Sit_talk)")
    write_clip(DIR, "AS_Sit_Show", skeleton, show, bones, FPS, "EFP seat: Lina, left leg crossed (mirrored)")
    log("wrote AS_Sit_Idle and AS_Sit_Show, %d frames each" % len(idle))


try:
    main()
    log("DONE")
except Exception as e:  # noqa: BLE001
    import traceback
    log("FAILED: %s\n%s" % (e, traceback.format_exc()))
out.close()
