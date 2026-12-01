"""The trooper's katana cut (spec: 카타나): one diagonal slash, two hands on the hilt, from over the left shoulder down
across the body to low on the right - the same diagonal the cut plane takes on screen (40° below the horizontal,
upper left to lower right). Played once at the cut, during the 0.3 s lunge (EFPPlayer, Slashing):

  AS_Trooper_Slash  0.3 s: wound up (chest turned left, hands raised over the left shoulder), the swing in 0.09 s
                    (eased out, chest unwinding past square, leaning into it), then held through the follow-through.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/make_trooper_slash.py" -unattended -nosplash -nullrhi
Writes /Game/EFP/Anims/Trooper/AS_Trooper_Slash and Saved/trooper_slash.log.
"""
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from posekit import *  # noqa: E402,F403

BASE = "/Game/EFP/Anims/Trooper/On_Air_Anim"
DIR = "/Game/EFP/Anims/Trooper"
LOG = unreal.Paths.project_saved_dir() + "trooper_slash.log"
FPS = 60
WIND_TWIST = 28.0     # deg: chest turned left, winding up
STRIKE_TWIST = -32.0  # deg: and unwound past square to the right at the end of the swing
STRIKE_LEAN = 14.0    # deg: leaning into the cut
SWING_START, SWING_END, CLIP = 0.04, 0.13, 0.30

out = open(LOG, "w", encoding="utf-8")


def log(s):
    out.write(str(s) + "\n")
    out.flush()


base_anim, base, BONES = base_pose(BASE)
skeleton = base_anim.get_editor_property("skeleton")
ARM = length(base, "upperarm_r", "lowerarm_r", "hand_r")
log("bones %d, arm %.1f cm" % (len(BONES), ARM))


def hands_at(pose, grip, elbow_way):
    """Both hands on the hilt at grip: the right hand on top, the left one just under it toward the blade's end."""
    pose = two_bone(pose, "upperarm_r", "lowerarm_r", "hand_r", grip, elbow_way)
    under = vadd(grip, vadd(vmul(U, -7.0), vmul(LEFT, 4.0)))
    pose = two_bone(pose, "upperarm_l", "lowerarm_l", "hand_l", under, vadd(elbow_way, vmul(LEFT, 0.6)))
    return pose


def slash_pose(k):
    """k 0: wound up over the left shoulder; 1: the cut finished low on the right."""
    pose = base
    twist = WIND_TWIST + (STRIKE_TWIST - WIND_TWIST) * k
    pose = turn_world(pose, "spine_02", qaxis(U, twist * 0.4))
    pose = turn_world(pose, "spine_04", qaxis(U, twist * 0.6))
    pose = turn_world(pose, "spine_02", qaxis(LEFT, -STRIKE_LEAN * k))
    sh_l, sh_r = wpos(pose, "upperarm_l"), wpos(pose, "upperarm_r")
    mid = vmul(vadd(sh_l, sh_r), 0.5)
    # The hands' path: from up over the left shoulder to low on the right, bowed out ahead so the arc passes in front.
    start = vadd(vadd(sh_l, vmul(U, ARM * 0.75)), vadd(vmul(LEFT, ARM * 0.15), vmul(F, -ARM * 0.05)))
    end = vadd(vadd(sh_r, vmul(U, -ARM * 0.95)), vadd(vmul(LEFT, -ARM * 0.35), vmul(F, ARM * 0.7)))
    grip = vadd(vlerp(start, end, k), vmul(F, ARM * 0.55 * math.sin(math.pi * k)))
    elbows = vnorm(vadd(vmul(U, -1.0), vmul(LEFT, -0.3 + 0.8 * (1.0 - k))))
    pose = hands_at(pose, grip, elbows)
    # Eyes on the cut
    pose = turn_world(pose, "head", qaxis(U, -twist * 0.5))
    log("k %.2f grip (%.0f, %.0f, %.0f) right hand (%.0f, %.0f, %.0f) left hand (%.0f, %.0f, %.0f) chest mid (%.0f, %.0f, %.0f)" % (
        (k,) + grip + wpos(pose, "hand_r") + wpos(pose, "hand_l") + mid))
    return pose


frames = []
n = int(round(CLIP * FPS))
for i in range(n + 1):
    t = i / float(FPS)
    if t <= SWING_START:
        k = 0.0
    elif t <= SWING_END:
        a = (t - SWING_START) / (SWING_END - SWING_START)
        k = 1.0 - (1.0 - a) ** 3  # whips through, slowing at the end
    else:
        k = 1.0 + 0.04 * math.sin(math.pi * min(1.0, (t - SWING_END) / (CLIP - SWING_END)))  # a hair past, back
    frames.append(locals_of(slash_pose(min(k, 1.04)), BONES))
path = write_clip(DIR, "AS_Trooper_Slash", skeleton, frames, BONES, FPS, "EFP katana slash")
log("wrote %s (%d frames)" % (path, len(frames)))
log("DONE")
