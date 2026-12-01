"""Photographs every system of the Melee Weapon Aura pack (/Game/MeleeWeaponAura_VFX, the copy the user brought in on
2026-11-26) as the pack made it, one at a time on its own demo weapon, for the user to pick the 媛뺥솕 +1..+10 effects.
Runs inside a -game process on the pack's demo map (nothing is saved; the editor can stay open):

  UnrealEditor.exe <repo>/FAproject.uproject /Game/MeleeWeaponAura_VFX/Maps/Demo -game -windowed -ResX=900 -ResY=900
      -nosound -ExecCmds="py <repo>/Tools/Forge/shoot_aura_pack.py"

Shots go to Saved/AuraPack/<V>_<NN>.png (Tools/Forge/aura_pack_sheet.ps1 lays them out five sheets of twelve).
"""
import os
import re
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AuraPack")
os.makedirs(OUT, exist_ok=True)
WARM = float(os.environ.get("EFP_AURA_WARM", "40"))  # s before the first shot (shaders compiling: 12 s left the first ones dark)
SETTLE = 2.2    # s each system runs alone before its shot
AFTER = 0.8     # s for the shot to be written
CAM_BACK = 230.0
CAM_UP = 10.0
RES = 900
SHOTS = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.screen_shot_dir()), "WindowsEditor")  # (where HighResShot writes in an editor build)
ONLY = [k for k in os.environ.get("EFP_AURA_ONLY", "").split(",") if k]  # e.g. "V1_01,V1_02" to shoot only those

log = open(os.path.join(OUT, "shoot.log"), "w")


def say(s):
    log.write(s + "\n")
    log.flush()


state = {"t": 0.0, "i": -1, "phase": "warm", "wait": WARM, "list": None, "cam": None, "pc": None, "handle": None}


def systems():
    rows = []
    for a in unreal.ObjectIterator(unreal.NiagaraActor):
        if not a.get_world() or a.get_world().get_name() != "Demo":
            continue
        c = a.get_editor_property("niagara_component")
        s = c.get_asset() if c else None
        if not s:
            continue
        m = re.search(r"V(\d)_0?(\d+)$", s.get_name())
        if not m:
            continue
        key = "V%s_%02d" % (m.group(1), int(m.group(2)))
        # (every system goes off; only the listed ones come back, one at a time)
        a.set_actor_hidden_in_game(True)
        c.deactivate()
        if ONLY and key not in ONLY:
            continue
        rows.append((key, a, c))
    rows.sort(key=lambda r: r[0])
    return rows


def setup():
    pc = None
    for p in unreal.ObjectIterator(unreal.PlayerController):
        if p.get_world() and p.get_world().get_name() == "Demo":
            pc = p
    if not pc:
        return False
    state["pc"] = pc
    # the default pawn is the camera (no spawning from Python in a game): no collision, no gravity
    pawn = pc.get_controlled_pawn() if hasattr(pc, "get_controlled_pawn") else pc.k2_get_pawn()
    pawn.set_actor_enable_collision(False)
    unreal.SystemLibrary.execute_console_command(pc, "EnableCheats")
    unreal.SystemLibrary.execute_console_command(pc, "fov 60")
    state["cam"] = pawn
    state["list"] = systems()
    # labels off; every system off until its turn
    for a in unreal.ObjectIterator(unreal.Actor):
        if a.get_world() and a.get_world().get_name() == "Demo" and "ColorText" in a.get_class().get_name():
            a.set_actor_hidden_in_game(True)
    for key, a, c in state["list"]:
        a.set_actor_hidden_in_game(True)
        c.deactivate()
    say("systems %d" % len(state["list"]))
    return True


def aim(a, c):
    b_origin, b_extent = a.get_actor_bounds(False)
    centre = b_origin
    cam_loc = unreal.Vector(centre.x + CAM_BACK + b_extent.z * 0.6, centre.y, centre.z + CAM_UP)
    rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, centre)
    state["cam"].set_actor_location_and_rotation(cam_loc, rot, False, True)
    state["pc"].set_control_rotation(rot)
    # (the view is the pawn's eye: put the eye, not the pawn, at cam_loc)
    eye = state["pc"].player_camera_manager.get_camera_location()
    off = unreal.Vector(cam_loc.x - eye.x, cam_loc.y - eye.y, cam_loc.z - eye.z)
    if True:
        say("eye off %s" % off)
    say("%s bounds origin %s extent %s" % (a.get_name(), centre, b_extent))


def tick(dt):
    try:
        step(dt)
    except Exception as e:
        import traceback
        say(traceback.format_exc())
        log.close()
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False) if state["pc"] else None


def step(dt):
    state["t"] += dt
    state["wait"] -= dt
    if state["wait"] > 0:
        return
    if state["phase"] == "warm":
        if not setup():
            state["wait"] = 1.0
            return
        state["phase"] = "next"
    if state["phase"] == "next":
        if state.get("pending"):
            # the shot HighResShot wrote since: renamed after its system
            new = sorted(set(os.listdir(SHOTS)) - state["before"]) if os.path.isdir(SHOTS) else []
            if new:
                os.replace(os.path.join(SHOTS, new[-1]), os.path.join(OUT, state["pending"] + ".png"))
            else:
                say("no shot for " + state["pending"])
            state["pending"] = None
        if state["i"] >= 0:
            key, a, c = state["list"][state["i"]]
            c.deactivate()
            a.set_actor_hidden_in_game(True)
        state["i"] += 1
        if state["i"] >= len(state["list"]):
            if state.get("pending") is not None:
                return
            say("done")
            log.close()
            unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False)
            unreal.unregister_slate_post_tick_callback(state["handle"])
            return
        key, a, c = state["list"][state["i"]]
        a.set_actor_hidden_in_game(False)
        c.reset_system()
        c.activate(True)
        aim(a, c)
        state["phase"] = "shoot"
        state["wait"] = SETTLE
        return
    if state["phase"] == "shoot":
        key, a, c = state["list"][state["i"]]
        eye = state["pc"].player_camera_manager.get_camera_location()
        say("%s eye %s" % (key, eye))
        state["before"] = set(os.listdir(SHOTS)) if os.path.isdir(SHOTS) else set()
        unreal.SystemLibrary.execute_console_command(state["pc"], "HighResShot 1")
        state["pending"] = key
        state["phase"] = "next"
        state["wait"] = AFTER


state["handle"] = unreal.register_slate_post_tick_callback(tick)
say("registered")
