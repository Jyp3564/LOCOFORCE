"""Small pose-authoring kit for the trooper's keyframed clips (Tools/Anim/make_trooper_*.py): vector / quaternion
helpers on plain tuples, mesh-space bone turns, a two-bone reach, pose blending and writing a clip.
Mesh space: +Y forward, +Z up, +X the character's left."""
import math
import unreal

L = unreal.AnimPoseSpaces.LOCAL
W = unreal.AnimPoseSpaces.WORLD
X = unreal.AnimPoseExtensions
OPTS = unreal.AnimPoseEvaluationOptions()

U = (0.0, 0.0, 1.0)
F = (0.0, 1.0, 0.0)
LEFT = (1.0, 0.0, 0.0)


def vadd(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def vsub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def vmul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def vdot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def vcross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def vlen(a): return math.sqrt(vdot(a, a))
def vlerp(a, b, t): return vadd(vmul(a, 1.0 - t), vmul(b, t))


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


def wpos(pose, bone): return vec(X.get_bone_pose(pose, bone, W).translation)


def turn_world(pose, bone, q):
    t = X.get_bone_pose(pose, bone, W)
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


def blend(pa, pb, t, bones):
    pose = pa
    for bone in bones:
        a = X.get_bone_pose(pa, bone, L)
        b = X.get_bone_pose(pb, bone, L)
        qa, qb = q_of(a), q_of(b)
        if vdot(qa[:3], qb[:3]) + qa[3] * qb[3] < 0.0:
            qb = tuple(-x for x in qb)
        q = tuple(qa[i] * (1.0 - t) + qb[i] * t for i in range(4))
        n = math.sqrt(sum(x * x for x in q))
        q = tuple(x / n for x in q)
        pose = X.set_bone_pose(pose, tf_of(vlerp(vec(a.translation), vec(b.translation), t), q, a.scale3d), bone, L)
    return pose


def ease(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def base_pose(anim_path, t=0.0):
    anim = unreal.load_asset(anim_path)
    pose = X.get_anim_pose_at_time(anim, t, OPTS)
    pose = X.set_bone_pose(pose, unreal.Transform(), "root", L)
    return anim, pose, [str(n) for n in X.get_bone_names(pose)]


def write_clip(folder, name, skeleton, frames, bones, fps, note):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        anim = unreal.load_asset(path)
    else:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        anim = tools.create_asset(name, folder, unreal.AnimSequence, factory)
    ctl = anim.get_editor_property("controller")
    ctl.open_bracket(unreal.Text(note))
    ctl.set_frame_rate(unreal.FrameRate(fps, 1))
    ctl.set_number_of_frames(unreal.FrameNumber(len(frames) - 1))
    for b in bones:
        ctl.add_bone_curve(b)
        ctl.set_bone_track_keys(b, [f[b].translation for f in frames], [f[b].rotation for f in frames], [f[b].scale3d for f in frames])
    ctl.close_bracket()
    unreal.EditorAssetLibrary.save_loaded_asset(anim, False)
    return path


def locals_of(pose, bones):
    return {b: X.get_bone_pose(pose, b, L) for b in bones}
