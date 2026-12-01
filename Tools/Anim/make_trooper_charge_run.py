"""The start of a sortie: standing on the rail; at the first Space down into the launch pose gathering power until
the second Space lets it go ("팡!"); then the run.

  AS_Trooper_Charge  1.0 s loop. The pose is taken from Vefects' Easy Impact Frames demo - Vexa's AirStomp held at
                     1.0 s (the pack's "EASY IMPACT FRAMES" key art; the user, 11-18: take the very same pose from Easy
                     Impact Frames): crouched low, chest folded forward, one arm flung up and back, the other down, the
                     back leg stretched low behind. It is a hold, so it becomes an idle: breathing and a trembling
                     build-up. Retargeted bone by bone (each bone pointed the way Vexa's points; the pelvis frame matched
                     from hips and spine; the feet put on the ground).
  AS_Trooper_Run     0.5 s sprint cycle keyed after the user's photo of a sprinter driving out of the blocks (11-18):
                     the body leaning well forward, the knee driven high in front, the other leg pushing off fully
                     straight behind, the arms pumping hard opposite the legs - the forward one bent with the hand at
                     the face, the back one swung high behind. Foot paths are keyed per leg and reached with two-bone IK.

(AnimGen, the engine plugin added for this, generates only motion it was trained on - its example database is four
walking clips - so it cannot produce a sprint or follow a photo; the clips are made here.)

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_trooper_charge_run.py" -unattended -nosplash -nullrhi
Writes both into /Game/EFP/Anims/Trooper and Saved/trooper_charge_run.log.
"""
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from posekit import *  # noqa: E402,F403

DIR = "/Game/EFP/Anims/Trooper"
LOG = unreal.Paths.project_saved_dir() + "trooper_charge_run.log"
out = open(LOG, "w", encoding="utf-8")


def log(s):
    out.write(str(s) + "\n")
    out.flush()


def qconj(q): return (-q[0], -q[1], -q[2], q[3])


def qrot(q, v):
    r = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), qconj(q))
    return (r[0], r[1], r[2])


def set_world_rot(pose, bone, q):
    t = X.get_bone_pose(pose, bone, W)
    return X.set_bone_pose(pose, tf_of(vec(t.translation), q, t.scale3d), bone, W)


def set_world_loc(pose, bone, loc):
    t = X.get_bone_pose(pose, bone, W)
    return X.set_bone_pose(pose, tf_of(loc, q_of(t), t.scale3d), bone, W)


def point(pose, bone, child, d):
    """Turn bone (world) so the line to child runs along d."""
    return turn_world(pose, bone, qbetween(vsub(wpos(pose, child), wpos(pose, bone)), d))


def frame_align(cur_up, cur_left, want_up, want_left):
    q1 = qbetween(cur_up, want_up)
    l1 = qrot(q1, cur_left)
    u = vnorm(want_up)
    a = vsub(l1, vmul(u, vdot(l1, u)))
    b = vsub(want_left, vmul(u, vdot(want_left, u)))
    return qmul(qbetween(a, b), q1)


def reach_arm(pose, side, target, pole):
    return two_bone(pose, "upperarm_" + side, "lowerarm_" + side, "hand_" + side, target, pole)


def swing_arm(pose, side, sx, upper_deg, fore_deg):
    """Arm by angles in the side (YZ) plane: 0 = hanging down, + forward (90 level ahead, 180 straight up), - back."""
    sh = wpos(pose, "upperarm_" + side)
    l1 = vlen(vsub(wpos(pose, "lowerarm_" + side), sh))
    l2 = vlen(vsub(wpos(pose, "hand_" + side), wpos(pose, "lowerarm_" + side)))
    a, b = math.radians(upper_deg), math.radians(fore_deg)
    elbow = vadd(sh, vmul(vnorm((sx * 0.12, math.sin(a), -math.cos(a))), l1))
    hand = vadd(elbow, vmul(vnorm((-sx * 0.12, math.sin(b), -math.cos(b))), l2))
    return reach_arm(pose, side, hand, vsub(elbow, vmul(vadd(sh, hand), 0.5)))


jump, BASE, BONES = base_pose("/Game/EFP/Anims/Trooper/Jump_Anim", 0.0)
skeleton = jump.get_editor_property("skeleton")
FOOT_FLAT_L = q_of(X.get_bone_pose(BASE, "foot_l", W))
FOOT_FLAT_R = q_of(X.get_bone_pose(BASE, "foot_r", W))
FOOT_GROUND = 10.0  # foot bone height with the sole on the ground
KNEE_GROUND = 6.0   # knee joint height with the knee on the ground

# ======================= the charge: Vexa's AirStomp hold =======================
VD = "/Game/Vefects/Easy_Impact_Frames/Demo/Stylized_Female_Character_Vexa/Animations/"
VEXA_CLIP, VEXA_T = "AirStomp_Vexa", 1.0
H = "Base-Human"
vidle = X.get_anim_pose_at_time(unreal.load_asset(VD + "Idle_Vexa"), 0.0, OPTS)
vp = X.get_anim_pose_at_time(unreal.load_asset(VD + VEXA_CLIP), VEXA_T, OPTS)
# Vexa's facing in its own mesh space: forward from the foot to the toes, left from the right hip to the left
v_fwd = vnorm(vsub(wpos(vidle, H + "LToes"), wpos(vidle, H + "LFoot")))
v_left = vnorm(vsub(wpos(vidle, H + "LThigh"), wpos(vidle, H + "RThigh")))
log("vexa idle: forward (%.2f, %.2f, %.2f) left (%.2f, %.2f, %.2f)" % (v_fwd + v_left))
# Turn Vexa's space into the trooper's (+Y forward, +X left, +Z up) about Z
yaw_fix = qbetween((v_fwd[0], v_fwd[1], 0.0), F)
mirror = vdot(qrot(yaw_fix, v_left), LEFT) < 0.0
log("mirror: %s" % mirror)


def V(bone):
    p = qrot(yaw_fix, wpos(vp, H + bone))
    return (-p[0], p[1], p[2]) if mirror else p


def vdir(a, b): return vnorm(vsub(V(b), V(a)))


def charge_base():
    pose = BASE
    # Pelvis: its frame (hips line and the line up to the chest) the way Vexa's lies
    mid_t = vmul(vadd(wpos(pose, "thigh_l"), wpos(pose, "thigh_r")), 0.5)
    mid_v = vmul(vadd(V("LThigh"), V("RThigh")), 0.5)
    q = frame_align(vsub(wpos(pose, "spine_02"), mid_t), vsub(wpos(pose, "thigh_l"), wpos(pose, "thigh_r")),
                    vsub(V("Spine2"), mid_v), vsub(V("LThigh"), V("RThigh")))
    pose = turn_world(pose, "pelvis", q)
    # Spine, neck, head
    pose = point(pose, "spine_01", "spine_03", vdir("Spine1", "Spine3"))
    pose = point(pose, "spine_03", "neck_01", vdir("Spine3", "Neck"))
    pose = point(pose, "neck_01", "head", vdir("Neck", "Head"))
    eyes_t = vmul(vadd(wpos(pose, "cc_base_l_eye"), wpos(pose, "cc_base_r_eye")), 0.5)
    eyes_v = vmul(vadd(V("LEyeBall"), V("REyeBall")), 0.5)
    pose = turn_world(pose, "head", qbetween(vsub(eyes_t, wpos(pose, "head")), vsub(eyes_v, V("Head"))))
    # Arms and legs, bone by bone
    for s, S in (("l", "L"), ("r", "R")):
        pose = point(pose, "clavicle_" + s, "upperarm_" + s, vdir(S + "Collarbone", S + "Upperarm1"))
        pose = point(pose, "upperarm_" + s, "lowerarm_" + s, vdir(S + "Upperarm1", S + "Forearm1"))
        pose = point(pose, "lowerarm_" + s, "hand_" + s, vdir(S + "Forearm1", S + "Palm"))
        pose = point(pose, "hand_" + s, "middle_01_" + s, vdir(S + "Palm", S + "Digit31"))
        pose = point(pose, "thigh_" + s, "calf_" + s, vdir(S + "Thigh", S + "Calf"))
        pose = point(pose, "calf_" + s, "foot_" + s, vdir(S + "Calf", S + "Foot"))
        pose = point(pose, "foot_" + s, "ball_" + s, vdir(S + "Foot", S + "Toes"))
    # Down onto the ground (the lowest of feet and knees touching it), the feet centred under the origin
    fl, fr = wpos(pose, "foot_l"), wpos(pose, "foot_r")
    kl, kr = wpos(pose, "calf_l"), wpos(pose, "calf_r")
    low = min(fl[2] - FOOT_GROUND, fr[2] - FOOT_GROUND, kl[2] - KNEE_GROUND, kr[2] - KNEE_GROUND)
    shift = (-(fl[0] + fr[0]) * 0.5, -(fl[1] + fr[1]) * 0.5, -low)
    pose = set_world_loc(pose, "pelvis", vadd(wpos(pose, "pelvis"), shift))
    # A foot left in the air by the trooper's other proportions is reached down onto the ground where it was
    for s in ("l", "r"):
        f, k = wpos(pose, "foot_" + s), wpos(pose, "calf_" + s)
        if f[2] > FOOT_GROUND + 2.0:
            q = q_of(X.get_bone_pose(pose, "foot_" + s, W))
            pole = vsub(k, vmul(vadd(wpos(pose, "thigh_" + s), f), 0.5))
            pose = two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, (f[0], f[1], FOOT_GROUND), pole)
            pose = set_world_rot(pose, "foot_" + s, q)
    return pose


CHARGE = charge_base()
FEET = (wpos(CHARGE, "foot_l"), wpos(CHARGE, "foot_r"))
FEET_Q = (q_of(X.get_bone_pose(CHARGE, "foot_l", W)), q_of(X.get_bone_pose(CHARGE, "foot_r", W)))
KNEES = (wpos(CHARGE, "calf_l"), wpos(CHARGE, "calf_r"))


def charge_pose(t):
    """The hold, alive: breathing (1 Hz) and trembling with gathered power (8 Hz); the feet stay planted."""
    tremble = math.sin(2.0 * math.pi * 8.0 * t)
    breath = math.sin(2.0 * math.pi * 1.0 * t)
    pose = set_world_loc(CHARGE, "pelvis", vadd(wpos(CHARGE, "pelvis"), (0.0, 0.0, 0.6 * tremble - 0.8 * breath)))
    pose = turn_world(pose, "spine_03", qaxis(LEFT, 1.5 * breath))
    for i, s in enumerate(("l", "r")):
        pose = two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, FEET[i], vsub(KNEES[i], vmul(vadd(wpos(pose, "thigh_" + s), FEET[i]), 0.5)))
        pose = set_world_rot(pose, "foot_" + s, FEET_Q[i])
    pose = turn_world(pose, "lowerarm_l", qaxis(LEFT, 1.2 * tremble))
    pose = turn_world(pose, "lowerarm_r", qaxis(LEFT, -1.2 * tremble))
    return pose


CHARGE_FPS = 30
frames = []
for i in range(CHARGE_FPS + 1):
    frames.append(locals_of(charge_pose((i % CHARGE_FPS) / float(CHARGE_FPS)), BONES))
path = write_clip(DIR, "AS_Trooper_Charge", skeleton, frames, BONES, CHARGE_FPS, "EFP charge: Easy Impact Frames AirStomp hold")
log("wrote %s from %s @ %.2f s" % (path, VEXA_CLIP, VEXA_T))
p0 = charge_pose(0.0)
for b in ("pelvis", "spine_05", "head", "upperarm_l", "hand_l", "upperarm_r", "hand_r", "calf_l", "foot_l", "calf_r", "foot_r"):
    log("  %-10s trooper (%.0f, %.0f, %.0f)" % ((b,) + wpos(p0, b)))
for b in ("Pelvis", "Ribcage", "Head", "LUpperarm1", "LPalm", "RUpperarm1", "RPalm", "LCalf", "LFoot", "RCalf", "RFoot"):
    log("  %-10s vexa    (%.0f, %.0f, %.0f)" % ((b,) + V(b)))

# ======================= the run: a sprinter's drive, after the photo =======================
RUN_FPS = 30
CYCLE = 0.5         # s per full stride pair
HIP_Z = 76.0        # pelvis height, a little low and driving
BOB = 2.5           # cm up/down, twice a cycle
LEAN = 42.0         # deg the trunk leans forward (the photo's drive)
HEAD_LIFT = 30.0    # deg the head comes back up to look ahead
PELVIS_TILT = 10.0
HIP_YAW = 7.0       # deg the hips turn with the swinging leg; the chest turns against them
# Foot path of one leg over its phase (0 = touch-down): (phase, forward cm, foot height cm, toe pitch deg)
FOOT_KEYS = [
    (0.00, 26.0, 10.0, 5.0),     # lands under-in-front of the hips
    (0.18, -6.0, 9.0, 0.0),      # mid-stance
    (0.38, -50.0, 15.0, -50.0),  # toe-off: the leg straight behind, pushing
    (0.54, -40.0, 50.0, -65.0),  # heel up to the seat
    (0.72, 14.0, 52.0, -35.0),   # knee driven high in front
    (0.88, 36.0, 26.0, -10.0),   # reaching down to land
]
# Arms (deg, upper/forearm): forward the hand comes to the face, back the arm swings high behind
ARM_FWD = (78.0, 165.0)
ARM_BACK = (-105.0, -85.0)


def catmull(p0, p1, p2, p3, u):
    return 0.5 * ((2 * p1) + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (-p0 + 3 * p1 - 3 * p2 + p3) * u * u * u)


def foot_at(phase):
    phase %= 1.0
    n = len(FOOT_KEYS)
    for i in range(n):
        a = FOOT_KEYS[i][0]
        b = FOOT_KEYS[i + 1][0] if i + 1 < n else 1.0
        if a <= phase < b:
            u = (phase - a) / (b - a)
            k = [FOOT_KEYS[(i + j) % n] for j in (-1, 0, 1, 2)]
            return tuple(catmull(k[0][c], k[1][c], k[2][c], k[3][c], u) for c in (1, 2, 3))
    return FOOT_KEYS[0][1:]


def run_pose(t):
    ph = (t / CYCLE) % 1.0
    pose = BASE
    # Pelvis: height with the bounce, tipped forward, turning with the legs
    yaw = HIP_YAW * math.sin(2.0 * math.pi * (ph - 0.25))
    p = X.get_bone_pose(pose, "pelvis", W)
    mid = vmul(vadd(wpos(pose, "thigh_l"), wpos(pose, "thigh_r")), 0.5)
    up_q = frame_align(vsub(wpos(pose, "spine_02"), mid), vsub(wpos(pose, "thigh_l"), wpos(pose, "thigh_r")), U, LEFT)
    q = qmul(qaxis(U, yaw), qmul(qaxis(LEFT, -PELVIS_TILT), qmul(up_q, q_of(p))))
    z = HIP_Z + BOB * math.cos(4.0 * math.pi * (ph - 0.25))
    pose = X.set_bone_pose(pose, tf_of((0.0, 0.0, z), q, p.scale3d), "pelvis", W)
    # Trunk leaning into the drive, chest turned against the hips; head up looking ahead
    lean = math.radians(LEAN)
    axis = (0.0, math.sin(lean), math.cos(lean))
    pose = point(pose, "spine_01", "neck_01", axis)
    pose = turn_world(pose, "spine_03", qaxis(axis, -yaw * 1.6))
    pose = turn_world(pose, "neck_01", qaxis(LEFT, HEAD_LIFT * 0.5))
    pose = turn_world(pose, "head", qaxis(LEFT, HEAD_LIFT * 0.5))
    # Legs: left at phase ph, right half a cycle later
    for s, sx, off, flat in (("l", 1.0, 0.0, FOOT_FLAT_L), ("r", -1.0, 0.5, FOOT_FLAT_R)):
        fy, fz, pitch = foot_at(ph + off)
        hip = wpos(pose, "thigh_" + s)
        pose = two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, (hip[0] - sx * 1.0, fy, fz), vadd(F, vmul(U, 0.2)))
        pose = set_world_rot(pose, "foot_" + s, qmul(qaxis(LEFT, pitch), qmul(qaxis(U, yaw * 0.5), flat)))
    # Arms opposite the legs: the right arm is forward when the left knee drives (phase ~0.8)
    a_r = 0.5 + 0.5 * math.cos(2.0 * math.pi * (ph - 0.80))
    for s, sx, a in (("r", -1.0, a_r), ("l", 1.0, 1.0 - a_r)):
        a = 0.5 + 0.5 * math.sin(math.pi * (a - 0.5))  # snappier at the ends
        pose = swing_arm(pose, s, sx, ARM_BACK[0] + (ARM_FWD[0] - ARM_BACK[0]) * a, ARM_BACK[1] + (ARM_FWD[1] - ARM_BACK[1]) * a)
    return pose


frames = []
n = int(round(CYCLE * RUN_FPS))
for i in range(n + 1):
    frames.append(locals_of(run_pose(CYCLE * (i % n) / float(n)), BONES))
path = write_clip(DIR, "AS_Trooper_Run", skeleton, frames, BONES, RUN_FPS, "EFP run: sprinter's drive after the photo")
log("wrote %s (%d frames, %.2f s)" % (path, len(frames), CYCLE))
for i in range(5):
    t = CYCLE * i / 5.0
    r = run_pose(t)
    log("  t=%.2f pelvis (%.0f, %.0f, %.0f) head (%.0f, %.0f, %.0f) knee_l (%.0f, %.0f, %.0f) foot_l (%.0f, %.0f, %.0f) foot_r (%.0f, %.0f, %.0f) hand_l (%.0f, %.0f, %.0f) hand_r (%.0f, %.0f, %.0f)" % (
        (t,) + wpos(r, "pelvis") + wpos(r, "head") + wpos(r, "calf_l") + wpos(r, "foot_l") + wpos(r, "foot_r") + wpos(r, "hand_l") + wpos(r, "hand_r")))
log("DONE")
