"""The trooper's kick (spec: 킥; user 11-18 with youtube.com/shorts/ULNyuBjtakw: "이거랑 똑같은 느낌으로 내려꽂는거"):
a diving rider kick - the body thrown back on a diagonal behind one straight leg driven down at the target, the sole
first, the other leg folded under it (knee up, foot by the straight leg's knee), the arms swept back, chin down looking
along the leg. Authored on the Tester's skeleton from the retargeted airborne idle (On_Air_Anim):

  AS_Trooper_KickStart  0.24 s, played once at the press: the glide pose snaps into a tuck (knees to the chest, arms in,
                        a little curled forward), holds it a moment, then the right leg is shot out along the kick line
                        and the body flung back behind it, overshooting a hair and settling.
  AS_Trooper_KickHold   0.5 s loop, the kick held while it travels: the leg shuddering a little (the air hitting it),
                        the arms fluttering in the wind, the chest breathing.

The kick line in mesh space (mesh +Y forward, +Z up, +X the character's left) is KICK_DROP degrees below forward; the
game turns the mesh so that line points along the kick's direction (EFPPlayer::UpdateModel).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_trooper_kick.py" -unattended -nosplash -nullrhi
Writes /Game/EFP/Anims/Trooper/AS_Trooper_Kick{Start,Hold} and Saved/trooper_kick.log.
"""
import math
import unreal

BASE = "/Game/EFP/Anims/Trooper/On_Air_Anim"
DIR = "/Game/EFP/Anims/Trooper"
LOG = unreal.Paths.project_saved_dir() + "trooper_kick.log"
FPS = 60

KICK_DROP = 55.0     # deg: the kick line below mesh forward (kept in sync with FEFPTuning::KickPoseDrop)
LEAN = 40.0          # deg: the whole body thrown back from upright behind the leg
ARCH = 8.0           # deg: the chest bent back a little more
TWIST = 14.0         # deg: the hips turned so the kicking (right) hip leads, the chest turned back against it
REACH = 0.985        # of the leg's length: the kicking leg (all but straight)
TUCK_FWD = 0.62      # of the leg's length ahead of the hip: the tucked feet
TUCK_DOWN = 0.30     # of the leg's length below it
TUCK_LEAN = -12.0    # deg: curled forward in the tuck
HEAD_DOWN = 28.0     # deg: chin down along the leg in the kick
SHUDDER = 1.2        # deg: the straight leg's shudder in the hold
FLUTTER = 4.0        # deg: the arms in the wind

L = unreal.AnimPoseSpaces.LOCAL
W = unreal.AnimPoseSpaces.WORLD
X = unreal.AnimPoseExtensions
opts = unreal.AnimPoseEvaluationOptions()
out = open(LOG, "w", encoding="utf-8")


def log(s):
    out.write(str(s) + "\n")
    out.flush()


# ---- vectors (x, y, z) and quaternions (x, y, z, w)
def vadd(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def vsub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def vmul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def vdot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def vcross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def vlen(a): return math.sqrt(vdot(a, a))


def vnorm(a):
    n = vlen(a)
    return vmul(a, 1.0 / n) if n > 1e-9 else (0.0, 0.0, 0.0)


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qaxis(axis, deg):
    a = vnorm(axis)
    h = math.radians(deg) * 0.5
    s = math.sin(h)
    return (a[0] * s, a[1] * s, a[2] * s, math.cos(h))


def qrot(q, v):
    p = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), (-q[0], -q[1], -q[2], q[3]))
    return (p[0], p[1], p[2])


def qbetween(a, b):
    a, b = vnorm(a), vnorm(b)
    c = vcross(a, b)
    d = vdot(a, b)
    if d < -0.9999:
        perp = vnorm(vcross(a, (1.0, 0.0, 0.0) if abs(a[0]) < 0.9 else (0.0, 1.0, 0.0)))
        return (perp[0], perp[1], perp[2], 0.0)
    q = (c[0], c[1], c[2], 1.0 + d)
    n = math.sqrt(sum(x * x for x in q))
    return tuple(x / n for x in q)


def vec(v): return (v.x, v.y, v.z)


def q_of(tf):
    r = tf.rotation
    return (r.x, r.y, r.z, r.w)


def tf_of(loc, q, scale=None):
    return unreal.Transform(unreal.Vector(*loc), unreal.Quat(*q).rotator(), scale or unreal.Vector(1.0, 1.0, 1.0))


def world(pose, bone): return X.get_bone_pose(pose, bone, W)
def wpos(pose, bone): return vec(world(pose, bone).translation)


def turn_world(pose, bone, q):
    """bone turned by q in mesh space about its own place (its children carried with it)."""
    t = world(pose, bone)
    return X.set_bone_pose(pose, tf_of(vec(t.translation), qmul(q, q_of(t)), t.scale3d), bone, W)


def two_bone(pose, upper, lower, end, target, pole_hint):
    a, b, c = wpos(pose, upper), wpos(pose, lower), wpos(pose, end)
    la, lb = vlen(vsub(b, a)), vlen(vsub(c, b))
    to = vsub(target, a)
    d = max(abs(la - lb) + 0.1, min(la + lb - 0.05, vlen(to)))
    dirn = vnorm(to)
    pole = vnorm(vsub(pole_hint, vmul(dirn, vdot(pole_hint, dirn))))
    cos_a = max(-1.0, min(1.0, (la * la + d * d - lb * lb) / (2.0 * la * d)))
    sin_a = math.sqrt(1.0 - cos_a * cos_a)
    knee = vadd(a, vadd(vmul(dirn, la * cos_a), vmul(pole, la * sin_a)))
    pose = turn_world(pose, upper, qbetween(vsub(b, a), vsub(knee, a)))
    b, c = wpos(pose, lower), wpos(pose, end)
    return turn_world(pose, lower, qbetween(vsub(c, b), vsub(target, b)))


def length(pose, a, b, c):
    return vlen(vsub(wpos(pose, b), wpos(pose, a))) + vlen(vsub(wpos(pose, c), wpos(pose, b)))


def blend(pa, pb, t):
    """Every bone's local transform t of the way from pa to pb."""
    pose = pa
    for bone in BONES:
        a = X.get_bone_pose(pa, bone, L)
        b = X.get_bone_pose(pb, bone, L)
        qa, qb = q_of(a), q_of(b)
        if vdot(qa[:3], qb[:3]) + qa[3] * qb[3] < 0.0:
            qb = tuple(-x for x in qb)
        q = tuple(qa[i] * (1.0 - t) + qb[i] * t for i in range(4))
        n = math.sqrt(sum(x * x for x in q))
        q = tuple(x / n for x in q)
        loc = vadd(vmul(vec(a.translation), 1.0 - t), vmul(vec(b.translation), t))
        pose = X.set_bone_pose(pose, tf_of(loc, q, a.scale3d), bone, L)
    return pose


def ease(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


U = (0.0, 0.0, 1.0)
F = (0.0, 1.0, 0.0)
LEFT = (1.0, 0.0, 0.0)
KD = vnorm(vsub(vmul(F, math.cos(math.radians(KICK_DROP))), vmul(U, math.sin(math.radians(KICK_DROP)))))
# The knee's way when the leg points down the kick line: ahead of it, square to it
KNEE_POLE = vnorm(vadd(vmul(F, math.sin(math.radians(KICK_DROP))), vmul(U, math.cos(math.radians(KICK_DROP)))))

base_anim = unreal.load_asset(BASE)
skeleton = base_anim.get_editor_property("skeleton")
base = X.get_anim_pose_at_time(base_anim, 0.0, opts)
base = X.set_bone_pose(base, unreal.Transform(), "root", L)
BONES = [str(n) for n in X.get_bone_names(base)]
log("bones %d, kick line (%.2f, %.2f, %.2f), knee pole (%.2f, %.2f, %.2f)" % ((len(BONES),) + KD + KNEE_POLE))
LEG = length(base, "thigh_r", "calf_r", "foot_r")
ARM = length(base, "upperarm_r", "lowerarm_r", "hand_r")
log("leg %.1f cm, arm %.1f cm" % (LEG, ARM))


def foot_flexed(pose, foot, ball, toes_way):
    """The foot turned at the ankle so its toes point toes_way (the sole square to the shin: a heel strike)."""
    return turn_world(pose, foot, qbetween(vsub(wpos(pose, ball), wpos(pose, foot)), toes_way))


def kick_pose(shudder=0.0, flutter=0.0, breath=0.0):
    pose = base
    # Thrown back behind the leg, the hips turned so the right hip leads
    pose = turn_world(pose, "pelvis", qaxis(LEFT, LEAN))
    pose = turn_world(pose, "pelvis", qaxis(U, TWIST))
    pose = turn_world(pose, "spine_02", qaxis(LEFT, ARCH * 0.5 + breath))
    pose = turn_world(pose, "spine_04", qaxis(LEFT, ARCH * 0.5))
    pose = turn_world(pose, "spine_03", qaxis(U, -TWIST * 0.8))
    # The kicking leg straight down the kick line, the sole first
    hip = wpos(pose, "thigh_r")
    line = vnorm(qrot(qaxis(LEFT, shudder), KD))
    pose = two_bone(pose, "thigh_r", "calf_r", "foot_r", vadd(hip, vmul(line, LEG * REACH)), KNEE_POLE)
    pose = foot_flexed(pose, "foot_r", "ball_r", vnorm(vadd(KNEE_POLE, vmul(KD, -0.15))))
    # The other leg folded under it: knee up and out, foot tucked in by the straight leg's knee
    knee_r = wpos(pose, "calf_r")
    tuck = vadd(vadd(knee_r, vmul(LEFT, 9.0)), vmul(KD, -6.0))
    pose = two_bone(pose, "thigh_l", "calf_l", "foot_l", tuck, vnorm(vadd(vadd(KNEE_POLE, vmul(LEFT, 0.35)), vmul(KD, 0.2))))
    pose = foot_flexed(pose, "foot_l", "ball_l", vnorm(vadd(vmul(KD, 0.8), vmul(KNEE_POLE, -0.2))))
    # Arms swept back past the head and out, the right (kicking side) further back; elbows soft
    back = vnorm(qrot(qaxis(LEFT, LEAN), (0.0, -1.0, 0.0)))
    for side, sx, swing, fl in (("r", -1.0, 0.0, flutter), ("l", 1.0, 0.25, -flutter * 0.8)):
        sh = wpos(pose, "upperarm_" + side)
        way = vnorm(vadd(vadd(vmul(KD, -0.62 + swing * 0.3), vmul(LEFT, 0.5 * sx)), vmul(back, 0.42 - swing)))
        way = qrot(qaxis(LEFT, fl), way)
        pose = two_bone(pose, "upperarm_" + side, "lowerarm_" + side, "hand_" + side, vadd(sh, vmul(way, ARM * 0.9)),
                        vnorm(vadd(vmul(KD, 0.6), vmul(back, 0.6))))
    # Chin down, eyes along the leg
    pose = turn_world(pose, "neck_01", qaxis(LEFT, -HEAD_DOWN * 0.45))
    pose = turn_world(pose, "head", qaxis(LEFT, -HEAD_DOWN * 0.55))
    return pose


def tuck_pose():
    pose = base
    pose = turn_world(pose, "pelvis", qaxis(LEFT, TUCK_LEAN))
    pose = turn_world(pose, "spine_03", qaxis(LEFT, TUCK_LEAN * 0.6))
    for side, sx in (("r", -1.0), ("l", 1.0)):
        hip = wpos(pose, "thigh_" + side)
        foot = vadd(vadd(hip, vmul(F, LEG * TUCK_FWD * (1.0 if side == "r" else 0.85))), vmul(U, -LEG * TUCK_DOWN))
        pose = two_bone(pose, "thigh_" + side, "calf_" + side, "foot_" + side, vadd(foot, vmul(LEFT, 4.0 * sx)), vnorm(vadd(F, U)))
        sh = wpos(pose, "upperarm_" + side)
        hand = vadd(vadd(sh, vmul(F, ARM * 0.45)), vadd(vmul(U, -ARM * 0.35), vmul(LEFT, -ARM * 0.22 * sx)))
        pose = two_bone(pose, "upperarm_" + side, "lowerarm_" + side, "hand_" + side, hand, vnorm(vadd(vmul(U, -1.0), vmul(LEFT, sx * 0.6))))
    pose = turn_world(pose, "head", qaxis(LEFT, -10.0))
    return pose


def write(name, frames, note):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        anim = unreal.load_asset(path)
    else:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        anim = tools.create_asset(name, DIR, unreal.AnimSequence, factory)
    ctl = anim.get_editor_property("controller")
    ctl.open_bracket(unreal.Text(note))
    ctl.set_frame_rate(unreal.FrameRate(FPS, 1))
    ctl.set_number_of_frames(unreal.FrameNumber(len(frames) - 1))
    for b in BONES:
        ctl.add_bone_curve(b)
        ctl.set_bone_track_keys(b, [f[b].translation for f in frames], [f[b].rotation for f in frames], [f[b].scale3d for f in frames])
    ctl.close_bracket()
    unreal.EditorAssetLibrary.save_loaded_asset(anim, False)
    log("wrote %s (%d frames, %.2f s)" % (path, len(frames), (len(frames) - 1) / float(FPS)))


def locals_of(pose):
    return {b: X.get_bone_pose(pose, b, L) for b in BONES}


def report(tag, pose):
    hip, foot = wpos(pose, "thigh_r"), wpos(pose, "foot_r")
    leg_dir = vnorm(vsub(foot, hip))
    ang = math.degrees(math.acos(max(-1.0, min(1.0, vdot(leg_dir, KD)))))
    head_up = vnorm(vsub(wpos(pose, "head"), wpos(pose, "pelvis")))
    body = math.degrees(math.acos(max(-1.0, min(1.0, vdot(head_up, vmul(KD, -1.0))))))
    log("%s: right leg %.1f deg off the kick line; body (pelvis->head) %.1f deg off the line's back; "
        "foot_r (%.0f, %.0f, %.0f) pelvis (%.0f, %.0f, %.0f) head (%.0f, %.0f, %.0f) foot_l (%.0f, %.0f, %.0f) "
        "hands (%.0f, %.0f, %.0f) (%.0f, %.0f, %.0f)" % ((tag, ang, body) + foot + wpos(pose, "pelvis") + wpos(pose, "head") +
                                                     wpos(pose, "foot_l") + wpos(pose, "hand_r") + wpos(pose, "hand_l")))


tuck = tuck_pose()
kick = kick_pose()
report("tuck", tuck)
report("kick", kick)
# overshoot: thrown back a little further, then settled
over = kick_pose(shudder=-2.0, breath=2.5)

# ---- start: base -> tuck (0.07) hold (0.10) -> kick with overshoot (0.17) -> settled (0.24)
frames = []
n = int(round(0.24 * FPS))
for i in range(n + 1):
    t = i / float(FPS)
    if t <= 0.07:
        pose = blend(base, tuck, ease(t / 0.07))
    elif t <= 0.10:
        pose = tuck
    elif t <= 0.17:
        k = (t - 0.10) / 0.07
        pose = blend(tuck, over, 1.0 - (1.0 - k) ** 3)
    else:
        pose = blend(over, kick, ease((t - 0.17) / 0.07))
    frames.append(locals_of(pose))
write("AS_Trooper_KickStart", frames, "EFP kick start")

# ---- hold: 0.5 s loop
frames = []
n = int(round(0.5 * FPS))
for i in range(n + 1):
    t = i / float(FPS)
    ph = 2.0 * math.pi * t / 0.5
    pose = kick_pose(shudder=SHUDDER * math.sin(ph * 5.0), flutter=FLUTTER * math.sin(ph * 2.0), breath=1.0 * math.sin(ph))
    frames.append(locals_of(pose))
write("AS_Trooper_KickHold", frames, "EFP kick hold")
report("hold t0", X.get_anim_pose_at_time(unreal.load_asset(DIR + "/AS_Trooper_KickHold"), 0.0, opts))
log("DONE")
