"""Moves the title tumbling pass's travel from the pelvis onto the root (2026-11-25, for the one-take title film).

AS_Title_Backflips (import_title_backflip.py) carries its ~20 m of travel in the pelvis, the root standing still: the
body then can't be blended into another clip (the pelvis would slide 20 m back) and its bounds stay behind it. This
puts the pelvis's ground-plane position (X, Y) on the root each key and leaves the pelvis only its height, then sets
bForceRootLock: the evaluated pose keeps the root at its reference place (the body stays over the component), and the
game reads the root track (UAnimSequence::ExtractRootTrackTransform) to carry the component down the deck.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/bake_title_root_motion.py" -unattended -nosplash -nullrhi

Run it once after import_title_backflip.py (it refuses a clip whose root already moves). Writes Saved/bake_title_root_motion.log.
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "bake_title_root_motion.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


import sys
CHAR = next((a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("char=")), "RyuPerf")  # (char=Grandma)
CLIP = "/Game/EFP/Anims/" + CHAR + "/AS_Title_Backflips"
lib = unreal.AnimationLibrary
anim = unreal.load_asset(CLIP)
keys = lib.get_num_keys(anim)
log("%s: %d keys, %.3f s" % (CLIP, keys, lib.get_sequence_length(anim)))


def pose(bone, k):
    return lib.get_bone_pose_for_frame(anim, bone, k, False)


root_last = pose("root", keys - 1).translation
if abs(root_last.x) + abs(root_last.y) > 50.0:
    log("root already carries the travel (%s): nothing done" % root_last)
    raise SystemExit(0)

V = unreal.Vector  # (converted to the FVector3f / FQuat4f keys by the binding)
Q = unreal.Quat
root_pos, root_rot, root_scl = [], [], []
pel_pos, pel_rot, pel_scl = [], [], []
for k in range(keys):
    r = pose("root", k)
    p = pose("pelvis", k)
    t = p.translation
    root_pos.append(V(t.x, t.y, r.translation.z))
    root_rot.append(Q(r.rotation.x, r.rotation.y, r.rotation.z, r.rotation.w))
    root_scl.append(V(1.0, 1.0, 1.0))
    pel_pos.append(V(0.0, 0.0, t.z))
    q = p.rotation
    pel_rot.append(Q(q.x, q.y, q.z, q.w))
    s = p.scale3d
    pel_scl.append(V(s.x, s.y, s.z))
    if k % 10 == 0 or k == keys - 1:
        log("  key %3d pelvis (%.1f, %.1f, %.1f)" % (k, t.x, t.y, t.z))

c = anim.get_editor_property("controller")
c.open_bracket("Title root motion", True)
try:
    c.add_bone_curve("root", True)
except Exception as e:
    log("  (add_bone_curve root: %s)" % e)
log("set root: %s" % c.set_bone_track_keys("root", root_pos, root_rot, root_scl, True))
log("set pelvis: %s" % c.set_bone_track_keys("pelvis", pel_pos, pel_rot, pel_scl, True))
c.close_bracket(True)
anim.set_editor_property("enable_root_motion", False)
anim.set_editor_property("force_root_lock", True)
anim.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.REF_POSE)
unreal.EditorAssetLibrary.save_asset(anim.get_path_name())

for k in (0, keys // 2, keys - 1):
    log("after: key %d root %s pelvis %s" % (k, pose("root", k).translation, pose("pelvis", k).translation))
log("DONE")
