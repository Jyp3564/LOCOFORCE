"""Retargets the trooper's clips from the 3D Platformer Game Bundle (user project 'ra', UE5 Manny skeleton) onto the
Tester (the user's own character, character_ref_hair7.fbx, set up in NobleThief - /Game/NobleThief/Characters/Tester).

The Tester's skeleton is AccuRIG's on the UE5 mannequin's bone names, so both IK rigs are the engine's auto-generated
ones; the retargeter maps the chains by name and aligns the Tester's A pose to Manny's (chain to chain).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Anim/retarget_platformer_to_tester.py" -unattended -nosplash -nullrhi

Writes /Game/EFP/Anims/Trooper/<clip> and Saved/retarget_platformer.log (per clip: length, frames, and where the
pelvis, head and feet are at its middle frame, to choose clips without opening them).
"""
import unreal

LOG = unreal.Paths.project_saved_dir() + "retarget_platformer.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


PB = "/Game/3DPlatformerGameBundle"
SRC_MESH = PB + "/Demo/ThirdPersonAssets/Characters/Mannequins/Meshes/Manny_Simple_SK"
TGT_MESH = "/Game/NobleThief/Characters/Tester/SK_Tester"
TGT_RIG = "/Game/NobleThief/Characters/Tester/IK_Tester"
RIGS = "/Game/EFP/Anims/Rigs"
OUT = "/Game/EFP/Anims/Trooper"

A = PB + "/Animations/"
M = PB + "/Demo/ThirdPersonAssets/Characters/Mannequins/Animations/"
CLIPS = [M + n for n in ("Idle_Anim", "Run_Fwd_Anim", "Land_Anim", "Fall_Loop_Anim", "Jump_Anim")] + [A + n for n in (
    "Sprint_Anim", "Sprint_Jump_Anim", "Jump_Anim", "Spin_Anim", "On_Air_Anim",
    "Fall_Loop_Anim", "Fall_Loop_A_Anim", "Fall_Loop_B_Anim", "To_Fall_Loop_A_Anim", "To_Fall_Loop_B_Anim",
    "Dive_Forward_A_Anim", "Dive_Downward_A_Anim", "Dive_Downward_B_Anim", "Dive_Downward_C_Anim",
    "Dive_Upward_A_Anim", "Dive_Upward_B_Anim", "Dive_Upward_C_Anim",
    "Dash_Forward_A_Anim", "Dash_Downward_A_Anim", "Dash_Upward_A_Anim",
    "Dash_Start__Forward_Anim", "Dash_Start_Downward_Anim", "Dash_Start_Upward_Anim",
    "Launch_Forward_Anim", "Launch_Downward_Anim", "Launch_Upward_Anim",
    "Spin_Dash_Forwrad_Anim", "Spin_Dash_Downward_Anim",
    "Homing_Attack_Anim", "HA_End_1_Anim", "HA_End_2_Anim", "Hit_Anim", "Miss_Target_Hit_Anim",
    "Land_Recov_Anim", "Land_Recovery_1A_Anim", "Land_Recovery_2A_Anim", "Quick_Land_Recov_Anim")]

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
reg = unreal.AssetRegistryHelpers.get_asset_registry()
S = unreal.RetargetSourceOrTarget


def fresh(folder, name, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)


src_mesh = unreal.load_asset(SRC_MESH)
tgt_mesh = unreal.load_asset(TGT_MESH)
tgt_rig = unreal.load_asset(TGT_RIG)
log("source %s | target %s | target rig %s" % (src_mesh, tgt_mesh, tgt_rig))

src_rig = fresh(RIGS, "IK_PlatformerManny", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
c = unreal.IKRigController.get_controller(src_rig)
c.set_skeletal_mesh(src_mesh)
for ch in [str(x.get_editor_property("chain_name")) for x in c.get_retarget_chains()]:
    c.remove_retarget_chain(ch)
c.apply_auto_generated_retarget_definition()
log("source rig root %s, %d chains" % (c.get_retarget_root(), len(c.get_retarget_chains())))
eal.save_asset(src_rig.get_path_name())

rtg = fresh(RIGS, "RTG_PlatformerManny_to_Tester", unreal.IKRetargeter, unreal.IKRetargetFactory())
r = unreal.IKRetargeterController.get_controller(rtg)
r.remove_all_ops()
r.add_default_ops()
r.set_ik_rig(S.SOURCE, src_rig)
r.set_ik_rig(S.TARGET, tgt_rig)
r.assign_ik_rig_to_all_ops(S.SOURCE, src_rig)
r.assign_ik_rig_to_all_ops(S.TARGET, tgt_rig)
r.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
tc = unreal.IKRigController.get_controller(tgt_rig)
for ch in [str(x.get_editor_property("chain_name")) for x in tc.get_retarget_chains()]:
    if ch.endswith("Metacarpal"):
        r.set_source_chain("", ch)
for ch in [str(x.get_editor_property("chain_name")) for x in tc.get_retarget_chains()]:
    log("  map %s <- %s" % (ch, r.get_source_chain(ch)))
r.auto_align_all_bones(S.TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN)
log("ops %s" % [str(r.get_op_name(i)) for i in range(r.get_num_retarget_ops())])
eal.save_asset(rtg.get_path_name())

sources = []
for path in CLIPS:
    name = path.split("/")[-1]
    data = reg.get_asset_by_object_path(path + "." + name)
    if not data.is_valid():
        log("MISSING " + path)
        continue
    sources.append(data)

# (Two clips are called Jump_Anim / Fall_Loop_Anim: the mannequin's own get the prefix M_)
mann = [d for d in sources if "/Mannequins/" in str(d.package_name)]
bundle = [d for d in sources if "/Mannequins/" not in str(d.package_name)]
made = []
for group, prefix in ((bundle, ""), (mann, "M_")):
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        group, src_mesh, tgt_mesh, rtg, "", "", prefix, "", OUT, False, False, True)
    for ad in res:
        obj = ad.get_asset()
        if isinstance(obj, unreal.AnimSequence):
            unreal.AnimationLibrary.remove_all_animation_notify_tracks(obj)
            made.append(obj)
        eal.save_asset(obj.get_path_name())

X = unreal.AnimPoseExtensions
W = unreal.AnimPoseSpaces.WORLD
opts = unreal.AnimPoseEvaluationOptions()


def p(pose, bone):
    t = X.get_bone_pose(pose, bone, W).translation
    return "(%.0f,%.0f,%.0f)" % (t.x, t.y, t.z)


for anim in made:
    length = unreal.AnimationLibrary.get_sequence_length(anim)
    frames = unreal.AnimationLibrary.get_num_frames(anim)
    rows = []
    for k in (0.0, 0.5, 1.0):
        pose = X.get_anim_pose_at_time(anim, length * k * 0.999, opts)
        rows.append("t%.1f pelvis %s head %s footL %s footR %s handR %s" % (
            k, p(pose, "pelvis"), p(pose, "head"), p(pose, "foot_l"), p(pose, "foot_r"), p(pose, "hand_r")))
    log("%s %.2fs %d frames\n    %s" % (anim.get_name(), length, frames, "\n    ".join(rows)))
log("DONE %d clips" % len(made))
