"""The trooper's stances while scouting on the train (the 2026-11-19 readability report: the weapon picked shows on the
body itself, the HUD chips only back it up). Both are the standing idle (M_Idle_Anim) with the weapon's own business
laid over it, looping:

  AS_Trooper_IdleKick    loosening up for the kick, every 2.5 s: a light double bounce on the knees, then the weight
                         onto the left leg and the right foot lifted and shaken out, toe flicking.
  AS_Trooper_IdleKatana  the sword resting on the right shoulder: the right hand gripping it in front of the shoulder,
                         the blade laid back over it and out to the side, so it reads from behind (the scout camera)
                         (the prop follows the fist, EFPPlayer::UpdateKatanaProp: the blade
                         runs pinky -> index, its edge toward the fingers), a slow breathing sway (3.8 s).
  Each is as long as the idle (7.6 s) so it loops with it.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_trooper_stances.py" -unattended -nosplash -nullrhi
Writes both into /Game/EFP/Anims/Trooper and Saved/trooper_stances.log.
"""
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from posekit import *  # noqa: E402,F403

DIR = "/Game/EFP/Anims/Trooper"
BASE = DIR + "/M_Idle_Anim"
LOG = unreal.Paths.project_saved_dir() + "trooper_stances.log"
FPS = 30
RIGHT = vmul(LEFT, -1.0)
out = open(LOG, "w", encoding="utf-8")


def log(s):
    out.write(str(s) + "\n")
    out.flush()


def set_world_rot(pose, bone, q):
    t = X.get_bone_pose(pose, bone, W)
    return X.set_bone_pose(pose, tf_of(vec(t.translation), q, t.scale3d), bone, W)


def set_world_loc(pose, bone, loc):
    t = X.get_bone_pose(pose, bone, W)
    return X.set_bone_pose(pose, tf_of(loc, q_of(t), t.scale3d), bone, W)


def wq(pose, bone): return q_of(X.get_bone_pose(pose, bone, W))


base_anim = unreal.load_asset(BASE)
skeleton = base_anim.get_editor_property("skeleton")
IDLE_LEN = unreal.AnimationLibrary.get_sequence_length(base_anim)
_, first, BONES = base_pose(BASE)
log("idle %.2f s, %d bones; legs %s, arm %s" % (IDLE_LEN, len(BONES),
    all(b in BONES for b in ("thigh_l", "calf_l", "foot_l", "thigh_r", "calf_r", "foot_r")),
    all(b in BONES for b in ("upperarm_r", "lowerarm_r", "hand_r", "index_01_r", "pinky_01_r", "middle_01_r"))))


def idle_at(t):
    """The standing idle at t (looped), root zeroed like the other clips."""
    pose = X.get_anim_pose_at_time(base_anim, math.fmod(t, IDLE_LEN), OPTS)
    return X.set_bone_pose(pose, unreal.Transform(), "root", L)


def loop_len(want):
    """A whole number of idle loops close to want, so the clip loops cleanly."""
    return IDLE_LEN * max(1, int(round(want / IDLE_LEN)))


def beat_len(clip, want):
    """The overlay's own period: the clip split evenly into beats close to want (the idle itself is 7.6 s)."""
    return clip / max(1, int(round(clip / want)))


def plant(pose, side, foot_at, foot_q, knee_way):
    """Reach the leg's foot to foot_at, its sole kept turned as foot_q."""
    pose = two_bone(pose, "thigh_" + side, "calf_" + side, "foot_" + side, foot_at, knee_way)
    return set_world_rot(pose, "foot_" + side, foot_q)


# ----- The kick: loosening up -----
def kick_pose(t, clip):
    pose = idle_at(t)
    beat = beat_len(clip, 2.5)
    p = math.fmod(t, beat) / beat if t < clip else 0.0
    feet = {s: (wpos(pose, "foot_" + s), wq(pose, "foot_" + s)) for s in ("l", "r")}
    # Bounce twice on the knees in the first half
    dip = 3.5 * math.sin(2.0 * math.pi * p * 2.0) ** 2 if p < 0.5 else 0.0
    # Second half: the weight onto the left leg, the right foot up and shaken out
    q = max(0.0, min(1.0, (p - 0.52) / 0.42))
    env = math.sin(math.pi * q) if 0.0 < q < 1.0 else 0.0
    env = env * env * (3.0 - 2.0 * env)
    shift = vadd(vmul(LEFT, 5.0 * env), vmul(U, -dip - 1.5 * env))
    pose = set_world_loc(pose, "pelvis", vadd(wpos(pose, "pelvis"), shift))
    pose = turn_world(pose, "spine_03", qaxis(F, -4.0 * env))  # leaning a touch over the standing leg
    knees = vadd(F, vmul(U, 0.1))
    pose = plant(pose, "l", feet["l"][0], feet["l"][1], knees)
    shake = math.sin(2.0 * math.pi * q * 3.0)
    foot_r = vadd(feet["r"][0], vadd(vmul(U, 11.0 * env), vadd(vmul(F, 9.0 * env * shake), vmul(RIGHT, 3.0 * env))))
    flick = qmul(qaxis(LEFT, 22.0 * env * math.sin(2.0 * math.pi * q * 3.0 + 0.9)), feet["r"][1])
    pose = plant(pose, "r", foot_r, flick, knees)
    return pose


# ----- The katana: the sword on the shoulder -----
def katana_pose(t, clip):
    pose = idle_at(t)
    beat = beat_len(clip, 3.8)
    p = math.fmod(t, beat) / beat if t < clip else 0.0
    sway = math.sin(2.0 * math.pi * p)
    shoulder = wpos(pose, "upperarm_r")
    # The fist in front of the shoulder, a little under it and out; it rises and falls with the breathing.
    fist = vadd(shoulder, vadd(vmul(F, 21.0), vadd(vmul(U, -9.0 + 1.2 * sway), vmul(RIGHT, 7.0))))
    elbow_way = vnorm(vadd(vmul(U, -1.0), vadd(vmul(RIGHT, 0.55), vmul(F, 0.25))))
    pose = two_bone(pose, "upperarm_r", "lowerarm_r", "hand_r", fist, elbow_way)
    # The grip (pinky -> index) laid back and up over the shoulder and out to the side, so the blade stands clear
    # of the body seen from behind (the scout camera), the edge (toward the fingers) turned up.
    blade = vnorm(vadd(vmul(F, -0.5), vadd(vmul(U, 0.72), vmul(RIGHT, 0.48))))
    along = vsub(wpos(pose, "index_01_r"), wpos(pose, "pinky_01_r"))
    pose = turn_world(pose, "hand_r", qbetween(along, blade))
    edge = vsub(wpos(pose, "middle_01_r"), wpos(pose, "hand_r"))
    edge = vsub(edge, vmul(blade, vdot(edge, blade)))
    up = vsub(U, vmul(blade, vdot(U, blade)))
    if vlen(edge) > 1e-3 and vlen(up) > 1e-3:
        pose = turn_world(pose, "hand_r", qbetween(edge, up))
    # Head turned a little toward the island ahead, chest open
    pose = turn_world(pose, "spine_04", qaxis(U, -4.0 + 1.5 * sway))
    if t == 0.0:
        log("katana: shoulder (%.0f, %.0f, %.0f) fist (%.0f, %.0f, %.0f) hand (%.0f, %.0f, %.0f) grip dir (%.2f, %.2f, %.2f)" % (
            shoulder + fist + wpos(pose, "hand_r") + vnorm(vsub(wpos(pose, "index_01_r"), wpos(pose, "pinky_01_r")))))
    return pose


for name, make, want in (("AS_Trooper_IdleKick", kick_pose, 2.6), ("AS_Trooper_IdleKatana", katana_pose, 3.0)):
    clip = loop_len(want)
    n = int(round(clip * FPS))
    frames = [locals_of(make(min(i / float(FPS), clip), clip), BONES) for i in range(n + 1)]
    path = write_clip(DIR, name, skeleton, frames, BONES, FPS, "EFP trooper stance")
    log("wrote %s (%.2f s, %d frames)" % (path, clip, len(frames)))
log("DONE")
out.close()
