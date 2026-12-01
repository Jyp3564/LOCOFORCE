"""The user's 媛뺥솕 colours (2026-11-26) tried on the pack systems they picked, for them to choose how a level's two
colours split. Nothing is saved: the colours go onto the running components only (user parameters, and dynamic copies
of the overlay materials). Runs in a -game process on the pack's demo map like shoot_aura_pack.py:

  UnrealEditor.exe <repo>/FAproject.uproject /Game/MeleeWeaponAura_VFX/Maps/Demo -game -windowed -ResX=900 -ResY=900
      -nosound -ExecCmds="py <repo>/Tools/Forge/shoot_aura_colours.py"

Each look is shot to Saved/Screenshots/WindowsEditor in LOOKS order; their names are written to Saved/AuraColours/order.txt.
  A  gradient - the overlay materials' own Color 1 -> Color 2 along the weapon: first colour -> second colour
  B  layers   - the overlay tinted the first colour, its noise layer the second
"""
import os
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AuraColours")
os.makedirs(OUT, exist_ok=True)
WARM = 40.0
SETTLE = 2.2
AFTER = 0.9
PACK = "/Game/MeleeWeaponAura_VFX/Materials/MI_WeaponOverlay/"

C = {  # draft colours (linear)
    "green": unreal.LinearColor(0.05, 1.0, 0.12, 1.0),
    "blue": unreal.LinearColor(0.05, 0.3, 1.0, 1.0),
    "purple": unreal.LinearColor(0.55, 0.05, 1.0, 1.0),
    "red": unreal.LinearColor(1.0, 0.03, 0.03, 1.0),
    "orange": unreal.LinearColor(1.0, 0.35, 0.02, 1.0),
    "yellow": unreal.LinearColor(1.0, 0.75, 0.05, 1.0),  # +10 (the user, 2026-11-27: 빛나는 노랑)
    "yellow86": unreal.LinearColor(1.0, 0.86, 0.08, 1.0),  # (tried first: lime on the sword)
    "yellow66": unreal.LinearColor(1.0, 0.66, 0.03, 1.0),
}
WHITE = unreal.LinearColor(1, 1, 1, 1)
# (label, system key, how, colour 1, colour 2)
LOOKS = []
for lvl, key, a, b in ((2, "V1_01", "green", "blue"), (4, "V2_01", "blue", "purple"), (6, "V3_01", "purple", "red"),
                       (8, "V4_01", "red", "orange")):
    LOOKS.append(("L%02d_%s_A" % (lvl, key), key, "A", a, b))
    LOOKS.append(("L%02d_%s_B" % (lvl, key), key, "B", a, b))
LOOKS.append(("L10_V5_01_V3_10", "V5_01", "M", None, None))  # V3_10's overlay materials on V5_01 (until 11-27)
# EFP_AURA_TEN=1: +10 in its yellow on V5_01, beside the old V3_10 look and +9's orange on the same sword
if os.environ.get("EFP_AURA_TEN"):
    LOOKS = [("L09_V5_01_orange", "V5_01", "A", "orange", "orange"), ("L10_V5_01_V3_10", "V5_01", "M", None, None),
             ("L10_V5_01_yellow", "V5_01", "A", "yellow", "yellow")]
    if os.environ.get("EFP_AURA_TEN") == "2":
        LOOKS = [("L09_V5_01_orange", "V5_01", "A", "orange", "orange")] + [("L10_V5_01_" + k, "V5_01", "A", k, k) for k in ("yellow86", "yellow", "yellow66")]

# what each picked system wears (read off the assets: Saved/AuraColours.json, the t3d export)
OVERLAY = {"V1_01": ("V1/MI_WeaponOverlay_1", "Noise/V1/MI_WeaponOverlayNoise_1"),
           "V2_01": ("V2/MI_WeaponOverlay_V2_1", "Noise/V1/MI_WeaponOverlayNoise_1"),
           "V3_01": ("V3/MI_WeaponOverlay_V3_1", "Noise/V3/MI_WeaponOverlayNoise_V3_1"),
           "V4_01": ("V4/MI_WeaponOverlay_V4_1", "Noise/V4/MI_WeaponOverlayNoise_V4_1"),
           "V5_01": ("V5/MI_WeaponOverlay_V5_1", "Noise/V5/MI_WeaponOverlayNoise_V5_1"),
           "V3_10": ("V3/MI_WeaponOverlay_V3_10", "Noise/V3/MI_WeaponOverlayNoise_V3_10")}
P_OV, P_NO = "02 - Material -> Weapon Overlay", "02 - Material -> Weapon Overlay Noise"
T_OV, T_NO = "03 - Color -> Overlay", "03 - Color -> Overlay Noise"

log = open(os.path.join(OUT, "shoot.log"), "w")


def say(s):
    log.write(s + "\n")
    log.flush()


def mi(path):
    m = unreal.load_asset(PACK + path)
    if not m:
        say("missing " + path)
    return m


state = {"i": -1, "phase": "warm", "wait": WARM, "pc": None, "cam": None, "sys": {}, "handle": None}


def setup():
    pc = None
    for p in unreal.ObjectIterator(unreal.PlayerController):
        if p.get_world() and p.get_world().get_name() == "Demo":
            pc = p
    if not pc:
        return False
    state["pc"] = pc
    pawn = pc.get_controlled_pawn()
    pawn.set_actor_enable_collision(False)
    unreal.SystemLibrary.execute_console_command(pc, "EnableCheats")
    unreal.SystemLibrary.execute_console_command(pc, "fov 60")
    state["cam"] = pawn
    import re
    for a in unreal.ObjectIterator(unreal.Actor):
        if a.get_world() and a.get_world().get_name() == "Demo" and "ColorText" in a.get_class().get_name():
            a.set_actor_hidden_in_game(True)
    for a in unreal.ObjectIterator(unreal.NiagaraActor):
        if not a.get_world() or a.get_world().get_name() != "Demo":
            continue
        c = a.get_editor_property("niagara_component")
        s = c.get_asset() if c else None
        a.set_actor_hidden_in_game(True)
        if c:
            c.deactivate()
        m = re.search(r"V(\d)_0?(\d+)$", s.get_name()) if s else None
        if m:
            state["sys"]["V%s_%02d" % (m.group(1), int(m.group(2)))] = (a, c)
    with open(os.path.join(OUT, "order.txt"), "w") as f:
        f.write("\n".join(l[0] for l in LOOKS))
    return True


def dress(c, how, c1, c2, key):
    pc = state["pc"]
    if how == "M":
        ov, no = OVERLAY["V3_10"]
        c.set_variable_material(P_OV, mi(ov))
        c.set_variable_material(P_NO, mi(no))
        return
    ov, no = OVERLAY[key]
    if how == "A":
        for name, path in ((P_OV, ov), (P_NO, no)):
            mid = unreal.MaterialLibrary.create_dynamic_material_instance(pc, mi(path))
            mid.set_vector_parameter_value("Color 1", C[c1])
            mid.set_vector_parameter_value("Color 2", C[c2])
            c.set_variable_material(name, mid)
        c.set_variable_linear_color(T_OV, WHITE)
        c.set_variable_linear_color(T_NO, WHITE)
    else:
        # the materials as the pack has them (white Color 1/2 or their own gradient) tinted
        for name, path in ((P_OV, ov), (P_NO, no)):
            mid = unreal.MaterialLibrary.create_dynamic_material_instance(pc, mi(path))
            mid.set_vector_parameter_value("Color 1", WHITE)
            mid.set_vector_parameter_value("Color 2", WHITE)
            c.set_variable_material(name, mid)
        c.set_variable_linear_color(T_OV, C[c1])
        c.set_variable_linear_color(T_NO, C[c2])


def aim(a):
    o, e = a.get_actor_bounds(False)
    cam = unreal.Vector(o.x + 230.0 + e.z * 0.6, o.y, o.z + 10.0)
    rot = unreal.MathLibrary.find_look_at_rotation(cam, o)
    state["cam"].set_actor_location_and_rotation(cam, rot, False, True)
    state["pc"].set_control_rotation(rot)


def step(dt):
    state["wait"] -= dt
    if state["wait"] > 0:
        return
    if state["phase"] == "warm":
        if not setup():
            state["wait"] = 1.0
            return
        state["phase"] = "next"
    if state["phase"] == "next":
        if state["i"] >= 0:
            a, c = state["sys"][LOOKS[state["i"]][1]]
            c.deactivate()
            a.set_actor_hidden_in_game(True)
        state["i"] += 1
        if state["i"] >= len(LOOKS):
            say("done")
            log.close()
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False)
            return
        label, key, how, c1, c2 = LOOKS[state["i"]]
        a, c = state["sys"][key]
        dress(c, how, c1, c2, key)
        a.set_actor_hidden_in_game(False)
        c.reset_system()
        c.activate(True)
        aim(a)
        state["phase"] = "shoot"
        state["wait"] = SETTLE
        return
    if state["phase"] == "shoot":
        say(LOOKS[state["i"]][0])
        unreal.SystemLibrary.execute_console_command(state["pc"], "HighResShot 1")
        state["phase"] = "next"
        state["wait"] = AFTER


def tick(dt):
    try:
        step(dt)
    except Exception:
        import traceback
        say(traceback.format_exc())
        log.close()
        unreal.unregister_slate_post_tick_callback(state["handle"])
        if state["pc"]:
            unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False)


state["handle"] = unreal.register_slate_post_tick_callback(tick)
