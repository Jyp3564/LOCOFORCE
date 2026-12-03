"""The character select's seated clips (the user, 2026-11-29: the select happens in the lounge of the train's last car, on its armchairs;
each character sits her own way, and the picked one shows who she is). Keyframed on each character's own skeleton
from her standing idle's first pose (no retarget source is left), looping:

  Grandma  AS_Sit_Idle  (2026-12-03) sitting tall: back against the chair, chin up, knees apart, hands planted on
                        her knees; a proud "흥" turn of the head once a loop.
           AS_Sit_Show  (2026-12-03) pretending her back hurts: hunched, the right hand rubbing the small of her back,
                        the left on her knee, head shaking; she peeks up halfway, then goes back to it.
  RyuPerf  AS_Sit_Idle  sitting back easy, hands on the armrests, head tilting to a tune, one heel tapping.
           AS_Sit_Show  a dance in her seat, 8 beats at 120 bpm: shoulders rolling side to side, the hands pumping
                        in front of her (4 beats), then one hand pointing up and out, the other on her waist,
                        swapping sides (4 beats); the head nods on the beat, the heels tap in turn.

Mesh space: +Y forward, +Z up, +X her left; origin on the floor under her hips; the cushion is SEAT cm up
(AEFPCharacterSelect puts the mesh there; FEFPCoachLounge).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_seat_clips.py" -unattended -nosplash -nullrhi
Writes the clips into /Game/EFP/Anims/<Id> and Saved/seat_clips.log.
"""
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from posekit import *  # noqa: E402,F403

SEAT = 44.0      # cushion top over the floor (the presidential coach's yellow armchair, FEFPCoachLounge)
ARM = 68.0       # its armrests' tops, ARM_OUT either side of the middle
ARM_OUT = 29.0
HIP_OVER = 9.0   # the hip joints over the cushion
# the collarbone's share of an arm's swing, and its most (degrees): 0.3 / 18 still left Grandma's vest strap apart from
# the sleeve with the hand behind her; 0.7 / 35 closes it (compared in shots 2026-12-03). "shrug=0.3" on the command line to try others
SHRUG = next((float(a.split("=")[1]) for a in sys.argv[1:] if a.startswith("shrug=")), 0.7)
SHRUG_MAX = next((float(a.split("=")[1]) for a in sys.argv[1:] if a.startswith("shrugmax=")), 35.0)
FPS = 30
RIGHT = vmul(LEFT, -1.0)
BACK = vmul(F, -1.0)
DOWN = vmul(U, -1.0)
LOG = unreal.Paths.project_saved_dir() + "seat_clips.log"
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
def lean(pose, bone, deg): return turn_world(pose, bone, qaxis(LEFT, -deg))   # + forward
def roll(pose, bone, deg): return turn_world(pose, bone, qaxis(F, deg))        # + to her left
def twist(pose, bone, deg): return turn_world(pose, bone, qaxis(U, -deg))      # + to her left
def side(s): return LEFT if s == "l" else RIGHT
def wave(x): return math.sin(2.0 * math.pi * x)


def smooth(a, b, x):
    return ease((x - a) / (b - a)) if b != a else (1.0 if x >= a else 0.0)


class Sitter:
    def __init__(self, char):
        self.dir = "/Game/EFP/Anims/" + char
        self.anim = unreal.load_asset(self.dir + "/M_Idle_Anim")
        self.skeleton = self.anim.get_editor_property("skeleton")
        _, self.stand, self.bones = base_pose(self.dir + "/M_Idle_Anim")
        self.spine = [b for b in ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05") if b in self.bones]
        self.neck = "neck_01" if "neck_01" in self.bones else "head"
        p = self.stand
        self.foot = {s: (wpos(p, "foot_" + s), wq(p, "foot_" + s)) for s in ("l", "r")}
        self.thigh_len = vlen(vsub(wpos(p, "calf_l"), wpos(p, "thigh_l")))
        self.calf_len = vlen(vsub(wpos(p, "foot_l"), wpos(p, "calf_l")))
        pelvis, hip = wpos(p, "pelvis"), wpos(p, "thigh_l")
        self.pelvis_z = SEAT + HIP_OVER + (pelvis[2] - hip[2])
        log("%s: %d bones, spine %s, thigh %.1f calf %.1f, standing pelvis (%.1f, %.1f, %.1f) hip (%.1f, %.1f, %.1f) ankle z %.1f, head z %.1f" % (
            char, len(self.bones), self.spine, self.thigh_len, self.calf_len, pelvis[0], pelvis[1], pelvis[2], hip[0], hip[1], hip[2],
            self.foot["l"][0][2], wpos(p, "head")[2]))

    def sit(self, lean_deg=0.0, drop=0.0, shift=(0.0, 0.0, 0.0)):
        """Hips on the cushion, the whole back leant lean_deg forward (shared down the spine)."""
        pose = self.stand
        pose = set_world_loc(pose, "pelvis", vadd((0.0, 0.0, self.pelvis_z - drop), shift))
        pose = lean(pose, "pelvis", lean_deg * 0.3)
        per = lean_deg * 0.7 / max(1, len(self.spine))
        for b in self.spine:
            pose = lean(pose, b, per)
        return pose

    def legs(self, pose, spread=3.0, forward=0.0, lift=None, toe=None):
        """Thighs out along the cushion, shins down, soles flat on the floor (lift / toe: cm and degrees per side)."""
        lift = lift or {}
        toe = toe or {}
        for s in ("l", "r"):
            hip = wpos(pose, "thigh_" + s)
            ankle_z = self.foot[s][0][2] + lift.get(s, 0.0)
            reach = self.thigh_len + self.calf_len - 0.5
            drop = hip[2] - ankle_z
            far = math.sqrt(max(1.0, reach * reach - drop * drop))
            y = hip[1] + min(self.thigh_len * 0.97 + forward, far)
            target = vadd((hip[0], y, ankle_z), vmul(side(s), spread))
            pose = two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, target, vadd(U, vmul(F, 0.4)))
            q = self.foot[s][1]
            if toe.get(s):
                q = qmul(qaxis(LEFT, toe[s]), q)  # toes up, the heel down
            pose = set_world_rot(pose, "foot_" + s, q)
        return pose

    def hand(self, pose, s, target, elbow, shrug=SHRUG, shrug_max=SHRUG_MAX):
        """Two-bone IK to the hand target; the collarbone first takes shrug of the arm's swing (at most shrug_max
        degrees). With the arm swinging alone the shoulder stayed put and the clothes over it (Grandma's vest) opened
        at the armhole: the arm looked apart from the body (the user, 2026-12-03: "몸통과 팔이 분리된 것 같이")."""
        cl = "clavicle_" + s
        if shrug > 0.0 and cl in self.bones:
            sh = wpos(pose, "upperarm_" + s)
            q = qbetween(vsub(wpos(pose, "lowerarm_" + s), sh), vsub(target, sh))
            w = max(-1.0, min(1.0, q[3]))
            deg = math.degrees(2.0 * math.acos(w))
            if deg > 0.5:
                axis = (q[0], q[1], q[2])
                pose = turn_world(pose, cl, qaxis(axis, min(shrug_max, deg * shrug)))
        return two_bone(pose, "upperarm_" + s, "lowerarm_" + s, "hand_" + s, target, elbow)

    def on_lap(self, pose, s, along=0.55, inward=2.0, up=8.0):
        hip, knee = wpos(pose, "thigh_" + s), wpos(pose, "calf_" + s)
        at = vadd(vlerp(hip, knee, along), vadd(vmul(U, up), vmul(side(s), -inward)))
        return self.hand(pose, s, at, vnorm(vadd(vmul(side(s), 0.7), vadd(vmul(BACK, 0.5), vmul(DOWN, 0.6)))))

    def write(self, name, make, length, note):
        n = int(round(length * FPS))
        frames = []
        for i in range(n + 1):
            t = (i % n) / float(FPS)  # the last frame is the first: a clean loop
            frames.append(locals_of(make(t, length), self.bones))
        path = write_clip(self.dir, name, self.skeleton, frames, self.bones, FPS, note)
        p = make(0.0, length)
        log("  wrote %s (%.2f s): head (%.1f, %.1f, %.1f) hands L (%.1f, %.1f, %.1f) R (%.1f, %.1f, %.1f) knees L (%.1f, %.1f, %.1f) feet L (%.1f, %.1f, %.1f)" % (
            (path, length) + wpos(p, "head") + wpos(p, "hand_l") + wpos(p, "hand_r") + wpos(p, "calf_l") + wpos(p, "foot_l")))


# ----- Grandma -----
def grandma():
    g = Sitter("Grandma")

    # (2026-12-03, the user: "할머니 저 앉아 있는 것도 좀 당당하게 앉아 있도록 하자 그러고 골라지면 허리 아픈 척 하고")
    # (her hands on the knees, not the armrests: arms spread out to the armrests opened her vest at the armholes - the
    # user: "몸통과 팔이 분리된 것 같이". Her vest takes the arms only near where they hang.)
    def idle(t, length):
        # sitting tall and proud: back against the chair, chest out, chin up, knees apart, both hands planted on the
        # knees, elbows a little out; once a loop the chin goes up a little more and the head turns aside ("흥"), and back
        p = t / length
        breath = wave(t / 3.0)
        hmph = smooth(0.45, 0.55, p) * (1.0 - smooth(0.72, 0.85, p))
        pose = g.sit(-6.0 + 0.6 * breath)
        pose = lean(pose, g.spine[-1], -4.0 - 0.8 * breath)
        pose = g.legs(pose, spread=12.0, forward=3.0)
        pose = lean(pose, g.neck, -2.0)
        pose = lean(pose, "head", -7.0 - 5.0 * hmph)
        pose = twist(pose, "head", 14.0 * hmph)
        for s in ("l", "r"):
            pose = g.on_lap(pose, s, along=0.78, inward=-1.0, up=7.0)
        return pose

    # (AEFPCharacterSelect's wince follows this: on the face but for the peek, GrandmaPeek* there = these shares)
    peek_in, peek_up, peek_down, peek_out = 0.52, 0.60, 0.74, 0.84

    def show(t, length):
        # picked: "아이고 허리야" - hunched forward, the right hand rubbing the small of her back in little circles, the
        # left gripping her knee, the head hung and shaking slowly; halfway she peeks up (is anyone looking?), then
        # back to it
        p = t / length
        peek = smooth(peek_in, peek_up, p) * (1.0 - smooth(peek_down, peek_out, p))
        sigh = wave(p)
        pose = g.sit(20.0 - 9.0 * peek + 1.5 * sigh)
        # turned a little to her left, so the arm behind her shows from the front
        for b in g.spine[1:]:
            pose = twist(pose, b, 20.0 * (1.0 - 0.4 * peek) / max(1, len(g.spine) - 1))
        pose = g.legs(pose, spread=6.0, forward=-2.0)
        pose = twist(pose, g.neck, -15.0 * (1.0 - 0.4 * peek))             # the face still to the front
        pose = lean(pose, g.neck, 6.0 * (1.0 - peek) - 4.0 * peek)
        pose = lean(pose, "head", 9.0 * (1.0 - peek) - 8.0 * peek)
        pose = roll(pose, "head", -8.0 * (1.0 - peek))
        pose = twist(pose, "head", 7.0 * wave(2.0 * p) * (1.0 - peek))     # 아이고~
        pose = g.on_lap(pose, "l", along=0.85, inward=0.0, up=6.0)
        # the right hand on the small of the back at her side (right behind her it was hidden from the close-up), the
        # elbow out, rubbing: 8 circles a loop, stopped while she peeks
        pelvis = wpos(pose, "pelvis")
        low_back = vadd(pelvis, vadd(vmul(RIGHT, 13.0), vadd(vmul(BACK, 6.0), vmul(U, 19.0))))
        r = 3.0 * (1.0 - peek)
        a = 2.0 * math.pi * 8.0 * p
        palm = vadd(low_back, vadd(vmul(RIGHT, r * math.cos(a)), vmul(U, r * math.sin(a))))
        pose = g.hand(pose, "r", palm, vnorm(vadd(vmul(RIGHT, 1.0), vadd(vmul(BACK, 0.25), vmul(U, 0.15)))))
        return pose

    g.write("AS_Sit_Idle", idle, 6.0, "EFP seat: Grandma sitting tall")
    g.write("AS_Sit_Show", show, 4.0, "EFP seat: Grandma's bad back (pretending)")


# ----- RyuPerf -----
def ryu_perf():
    r = Sitter("RyuPerf")
    beat = 0.5

    def beside(pose, s, lift=0.0):
        """The hand resting on the chair's armrest."""
        hip = wpos(pose, "thigh_" + s)
        at = vadd((0.0, hip[1] + 16.0, ARM + 4.0 + lift), vmul(side(s), ARM_OUT))
        return r.hand(pose, s, at, vnorm(vadd(vmul(side(s), 0.6), vmul(BACK, 1.0))))

    def idle(t, length):
        b = t / beat
        sway = wave(t / 4.0)
        tap = max(0.0, wave(b / 2.0)) ** 2
        pose = r.sit(-5.0 + 0.6 * wave(t / 2.0))
        pose = roll(pose, r.spine[-1], 1.5 * sway)
        pose = r.legs(pose, spread=1.5, forward=5.0, toe={"r": 14.0 * tap})
        pose = roll(pose, "head", 6.0 * sway)
        pose = lean(pose, "head", 1.5 * wave(b / 2.0))
        for s in ("l", "r"):
            pose = beside(pose, s)
        return pose

    def show(t, length):
        b = t / beat                      # 0 .. 8
        groove = wave(b / 2.0)            # side to side, once every two beats
        bounce = abs(math.sin(math.pi * b))
        point = smooth(3.6, 4.2, b) * (1.0 - smooth(7.6, 8.0, b))   # 0 pumping, 1 pointing
        swap = smooth(5.7, 6.3, b)                                    # 0 the right hand points, 1 the left
        pose = r.sit(2.0 + 2.5 * bounce, drop=0.6 * bounce, shift=vmul(LEFT, 1.5 * groove))
        pose = roll(pose, r.spine[0], 4.0 * groove)
        pose = roll(pose, r.spine[-1], 5.0 * groove)
        pose = twist(pose, r.spine[-1], 9.0 * wave(b / 2.0 + 0.25) * (1.0 - 0.5 * point))
        heel = {"l": max(0.0, groove), "r": max(0.0, -groove)}
        pose = r.legs(pose, spread=2.0, forward=2.0, toe={s: 16.0 * heel[s] for s in heel})
        pose = roll(pose, r.neck, -3.0 * groove)
        pose = roll(pose, "head", -5.0 * groove)
        pose = lean(pose, "head", 5.0 * bounce - 2.0)
        for s in ("l", "r"):
            sign = 1.0 if s == "l" else -1.0
            shoulder = wpos(pose, "upperarm_" + s)
            # pumping: the fists before the chest, one up as the other comes down, on the beat
            pump = vadd(shoulder, vadd(vmul(F, 24.0), vadd(vmul(U, -7.0 + 8.0 * sign * wave(b)), vmul(side(s), 1.0 + 3.0 * groove * sign))))
            pump_elbow = vnorm(vadd(vmul(DOWN, 1.0), vmul(side(s), 0.8)))
            # pointing: up and out to her own side; the other hand on the waist
            mine = swap if s == "l" else 1.0 - swap
            up_out = vadd(shoulder, vadd(vmul(side(s), 30.0), vadd(vmul(U, 22.0 + 3.0 * bounce), vmul(F, 16.0))))
            hip = wpos(pose, "thigh_" + s)
            waist = vadd(hip, vadd(vmul(side(s), 7.0), vadd(vmul(F, 5.0), vmul(U, 13.0))))
            aim = vlerp(waist, up_out, ease(mine))
            aim_elbow = vnorm(vlerp(vadd(vmul(side(s), 1.0), vmul(BACK, 0.7)), vadd(vmul(DOWN, 1.0), vmul(side(s), 0.4)), ease(mine)))
            target = vlerp(pump, aim, point)
            elbow = vnorm(vlerp(pump_elbow, aim_elbow, point))
            pose = r.hand(pose, s, target, elbow)
        return pose

    r.write("AS_Sit_Idle", idle, 8.0, "EFP seat: RyuPerf sitting back")
    r.write("AS_Sit_Show", show, 4.0, "EFP seat: RyuPerf dancing in her seat")


try:
    grandma()
    # (RyuPerf - Lina - sits cross-legged from the ActorCore clips since 2026-12-03: make_lina_sit_clips.py; pass "ryuperf"
    # to make the old keyframed ones again)
    if "ryuperf" in sys.argv[1:]:
        ryu_perf()
    log("DONE")
except Exception as e:  # noqa: BLE001
    import traceback
    log("FAILED: %s\n%s" % (e, traceback.format_exc()))
out.close()
