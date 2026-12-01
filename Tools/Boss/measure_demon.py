# FAproject - the first boss (1-5, Demon Bull, 2026-11-25): where the demon's bones are in its idle (mesh space, cm,
# at the 0.07 import scale NobleThief gave it), to place the head weak point and the club guard.
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<repo>/Tools/Boss/measure_demon.py" -unattended -nosplash -nullrhi
# -> Saved/measure_demon.log
import unreal

OUT = unreal.Paths.project_saved_dir() + "measure_demon.log"
open(OUT, "w").close()
X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()


def log(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


mesh = unreal.load_asset("/Game/Assets/Characters/Demon/SK_Demon")
b = mesh.get_bounds()
log("bounds origin %s extent %s" % (b.origin, b.box_extent))
log("materials %s" % [str(m.material_interface.get_path_name()) if m.material_interface else None for m in mesh.materials])
BONES = ["Root", "Bip001", "Bip001-Pelvis", "Bip001-Spine", "Bip001-Spine1", "Bip001-Neck", "D_Head", "FX_Top",
         "Bip001-R-Clavicle", "Bip001-R-UpperArm", "Bip001-R-Forearm", "Bip001-R-Hand",
         "Bip001-L-UpperArm", "Bip001-L-Forearm", "Bip001-L-Hand",
         "B_Weapon_handle", "B_Weapon01", "B_Weapon02", "B_Weapon03", "B_Weapon04", "B_Weapon05", "B_Weapon05_end",
         "Bip001-L-Foot", "Bip001-R-Foot"]
mod = unreal.SkeletonModifier()
mod.set_skeletal_mesh(mesh)
log("all bones: %s" % [str(n) for n in mod.get_all_bone_names()])
for path in ["/Game/Assets/Characters/Demon/SK_Demon_Anim", "/Game/Assets/Animation/DemonAnims/AS_Demon_idle2",
             "/Game/Assets/Animation/DemonAnims/AS_Demon_gethit1", "/Game/Assets/Animation/DemonAnims/AS_Demon_death1"]:
    anim = unreal.load_asset(path)
    log("== %s length %.2f" % (path, anim.get_play_length()))
    for t in (0.0, anim.get_play_length() * 0.5):
        pose = X.get_anim_pose_at_time(anim, t, opts)
        log(" t=%.2f" % t)
        for bn in BONES:
            try:
                tr = X.get_bone_pose(pose, bn, W)
                q = tr.rotation
                log("  %-20s %8.1f %8.1f %8.1f   rot %s" % (bn, tr.translation.x, tr.translation.y, tr.translation.z, q.rotator()))
            except Exception as e:
                log("  %s: %s" % (bn, e))
