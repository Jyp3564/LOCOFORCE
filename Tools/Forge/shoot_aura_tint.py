"""The odd 강화 levels are colour only (the user, 2026-11-26: "색만 입힌다" - no sparks, trail or smoke). Two ways to
colour the weapon, shot on the pack's demo sword for the user to pick (nothing saved; the editor can stay open):
  a  overlay - the pack's overlay material (a dynamic copy in the level's colour) as the mesh's overlay material:
     no Niagara at all
  b  glow    - the next even level's pack system with only its weapon and overlay emitters on (sparks, trail,
     smoke off), its overlay in the level's colour

  UnrealEditor.exe <repo>/FAproject.uproject /Game/MeleeWeaponAura_VFX/Maps/Demo -game -windowed -ResX=900 -ResY=900
      -nosound -ExecCmds="py <repo>/Tools/Forge/shoot_aura_tint.py"
Shots land in Saved/Screenshots/WindowsEditor in LOOKS order (Saved/AuraTint/order.txt).
"""
import os
import re
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AuraTint")
os.makedirs(OUT, exist_ok=True)
WARM, SETTLE, AFTER = 40.0, 2.2, 0.9
PACK = "/Game/MeleeWeaponAura_VFX/"
C = {"green": unreal.LinearColor(0.05, 1.0, 0.12, 1.0), "blue": unreal.LinearColor(0.05, 0.3, 1.0, 1.0),
     "purple": unreal.LinearColor(0.55, 0.05, 1.0, 1.0), "red": unreal.LinearColor(1.0, 0.03, 0.03, 1.0),
     "orange": unreal.LinearColor(1.0, 0.35, 0.02, 1.0)}
WHITE = unreal.LinearColor(1, 1, 1, 1)
OVERLAY = {"V1_01": ("V1/MI_WeaponOverlay_1", "Noise/V1/MI_WeaponOverlayNoise_1"),
           "V2_01": ("V2/MI_WeaponOverlay_V2_1", "Noise/V1/MI_WeaponOverlayNoise_1"),
           "V3_01": ("V3/MI_WeaponOverlay_V3_1", "Noise/V3/MI_WeaponOverlayNoise_V3_1"),
           "V4_01": ("V4/MI_WeaponOverlay_V4_1", "Noise/V4/MI_WeaponOverlayNoise_V4_1"),
           "V5_01": ("V5/MI_WeaponOverlay_V5_1", "Noise/V5/MI_WeaponOverlayNoise_V5_1")}
LOOKS = []
for lvl, key, col in ((1, "V1_01", "green"), (3, "V2_01", "blue"), (5, "V3_01", "purple"), (7, "V4_01", "red"),
                      (9, "V5_01", "orange")):
    LOOKS.append(("L%02d_a" % lvl, key, "a", col))
    LOOKS.append(("L%02d_b" % lvl, key, "b", col))
if os.environ.get("EFP_TINT_ONLY_A"):  # (only the overlay-material looks, e.g. on our own katana)
    LOOKS = [l for l in LOOKS if l[2] == "a"]
PARTICLES = ("Trail_Ribbon", "Smoke", "Sparks", "Sparks001")
log = open(os.path.join(OUT, "shoot.log"), "w")


def say(s):
    log.write(s + "\n")
    log.flush()


def mi(path):
    return unreal.load_asset(PACK + "Materials/MI_WeaponOverlay/" + path)


state = {"i": -1, "phase": "warm", "wait": WARM, "pc": None, "cam": None, "sys": {}, "prop": None, "handle": None}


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
    # a plain sword for (a): any static mesh actor of the demo, given the pack's demo sword
    for a in unreal.ObjectIterator(unreal.StaticMeshActor):
        if a.get_world() and a.get_world().get_name() == "Demo":
            sm = a.static_mesh_component
            sm.set_mobility(unreal.ComponentMobility.MOVABLE)
            sm.set_static_mesh(unreal.load_asset(os.environ.get("EFP_TINT_MESH") or PACK + "Demo/Meshes/MeleeWeapons/SM_Weapons_metal_sword"))
            a.set_actor_hidden_in_game(True)
            state["prop"] = a
            break
    with open(os.path.join(OUT, "order.txt"), "w") as f:
        f.write("\n".join(l[0] for l in LOOKS))
    say("prop %s" % (state["prop"].get_name() if state["prop"] else None))
    return True


def aim(a):
    o, e = a.get_actor_bounds(False)
    cam = unreal.Vector(o.x + 230.0 + e.z * 0.6, o.y, o.z + 10.0)
    rot = unreal.MathLibrary.find_look_at_rotation(cam, o)
    state["cam"].set_actor_location_and_rotation(cam, rot, False, True)
    state["pc"].set_control_rotation(rot)


def show(look):
    label, key, how, col = look
    a, c = state["sys"][key]
    ov, no = OVERLAY[key]
    if how == "a":
        p = state["prop"]
        p.set_actor_transform(a.get_actor_transform(), False, True)
        if os.environ.get("EFP_TINT_LEG"):
            # (the right-leg overlay copy, its mask opened up: does it draw at all?)
            mid = unreal.MaterialLibrary.create_dynamic_material_instance(state["pc"], unreal.load_asset("/Game/EFP/Player/Aura/M_EFP_LegOverlay"))
            mid.copy_material_instance_parameters(mi(ov), False)
            mid.set_scalar_parameter_value("Leg Cut Height", 10000.0)
            mid.set_scalar_parameter_value("Leg Inner", -10000.0)
        else:
            mid = unreal.MaterialLibrary.create_dynamic_material_instance(state["pc"], mi(ov))
        mid.set_vector_parameter_value("Color 1", C[col])
        mid.set_vector_parameter_value("Color 2", C[col])
        p.static_mesh_component.set_overlay_material(mid)
        p.set_actor_hidden_in_game(False)
        return p, None
    for name, path in (("02 - Material -> Weapon Overlay", ov), ("02 - Material -> Weapon Overlay Noise", no)):
        mid = unreal.MaterialLibrary.create_dynamic_material_instance(state["pc"], mi(path))
        mid.set_vector_parameter_value("Color 1", C[col])
        mid.set_vector_parameter_value("Color 2", C[col])
        c.set_variable_material(name, mid)
    c.set_variable_linear_color("03 - Color -> Overlay", WHITE)
    c.set_variable_linear_color("03 - Color -> Overlay Noise", WHITE)
    a.set_actor_hidden_in_game(False)
    c.reset_system()
    for e in PARTICLES:
        c.set_emitter_enable(e, False)
    c.activate(True)
    return a, c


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
        if state.get("shown"):
            a, c = state["shown"]
            if c:
                c.deactivate()
            a.set_actor_hidden_in_game(True)
        state["i"] += 1
        if state["i"] >= len(LOOKS):
            say("done")
            log.close()
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False)
            return
        state["shown"] = show(LOOKS[state["i"]])
        aim(state["sys"][LOOKS[state["i"]][1]][0])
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
