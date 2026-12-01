# FAproject - the weak points' aura in three layers (2026-11-26, the user: the pack's effect can be far showier - make
# it so; and the sparks went). All three are instances of M_EFP_WeakPointOverlay (the Melee Weapon Aura VFX pack's
# M_WeaponOverlay, Tools/Boss/make_demon_parts.py), told apart by the pack's own parameters:
#   MI_EFP_WeakPointOverlay_Noise  on the skin: streaks running over the part (brighter and faster than at first)
#   MI_EFP_WeakPointHalo           a copy of the part swollen a little ("WPO"): broader streaks crossing the skin's
#   MI_EFP_WeakPointFlames         a copy swollen further, the pack's noise tearing it into tongues that run up it
# AEFPBoss / BP_EFP_DemonBull wear them (AuraOverlay, AuraHalo, AuraFlames). Safe to run again: it re-sets these numbers.
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<repo>/Tools/Boss/make_weakpoint_layers.py" -unattended -nosplash -nullrhi
import unreal

OUT = unreal.Paths.project_saved_dir() + "make_weakpoint_layers.log"
DIR = "/Game/EFP/Boss"
eas = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
MEL = unreal.MaterialEditingLibrary
LC = unreal.LinearColor
lines = []


def instance(name, source):
    path = DIR + "/" + name
    mi = unreal.load_asset(path) if eas.does_asset_exist(path) else eas.duplicate_asset(DIR + "/" + source, path)
    return mi


def tune(mi, scalars=None, vectors=None, switches=None):
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, LC(*v))
    for k, v in (switches or {}).items():
        MEL.set_material_instance_static_switch_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    eas.save_loaded_asset(mi)
    lines.append("%s: scalars %s vectors %s" % (mi.get_name(),
        [(str(n), round(MEL.get_material_instance_scalar_parameter_value(mi, n), 3)) for n in MEL.get_scalar_parameter_names(mi)],
        [(str(n), str(MEL.get_material_instance_vector_parameter_value(mi, n))) for n in ("Base Control", "Noise Control", "Noise Control UV")]))


try:
    # Base Control = (R, G, power, A): glow = (height^power * R - G) * A; R 0, G -1 = even over the part, A its strength.
    tune(instance("MI_EFP_WeakPointOverlay_Noise", "MI_EFP_WeakPointOverlay_Noise"),
         vectors={"Base Control": (0.0, -1.0, 2.0, 10.0), "Noise Control UV": (6.0, 1.0, -0.3, -0.9)})
    # (The halo was first the pack's Fresnel rim: on this flat-shaded low-poly model that lit whole faces - a gold
    # statue, no pattern. It is a second run of streaks now, broader and crossing the skin's.)
    tune(instance("MI_EFP_WeakPointHalo", "MI_EFP_WeakPointOverlay_Noise"),
         scalars={"WPO": 4.0},
         vectors={"Base Control": (0.0, -1.0, 2.0, 9.0), "Noise Control UV": (2.5, 2.5, 0.5, -0.7)})
    tune(instance("MI_EFP_WeakPointFlames", "MI_EFP_WeakPointOverlay_Noise"),
         scalars={"WPO": 10.0},  # (22 pulled the model's flat-shaded faces apart: cracks)
         vectors={"Base Control": (0.0, -1.0, 2.0, 8.0), "Noise Control UV": (3.0, 1.5, 0.15, -1.3)})
except Exception as e:
    import traceback
    lines.append("FAILED: %s\n%s" % (e, traceback.format_exc()))
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
