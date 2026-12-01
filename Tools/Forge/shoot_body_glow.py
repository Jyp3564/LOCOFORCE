"""The kick's body glow (M_EFP_BodyGlow, Tools/Env/make_body_glow.py) on Grandma and RyuPerf standing on the character
select, for the user to judge against their reference ("자연스럽게 빛난다") and to pick how a level's two colours
split. Puts the glow's stencil bit on the two bodies and the material on the game's post-process volume, as
UEFPWeaponAura does for the trooper. Nothing saved.

  UnrealEditor.exe <repo>/FAproject.uproject /Game/EFP/Maps/EFP_Main -game -windowed -ResX=1280 -ResY=720 -nosound
      -EFPNoTitle -EFPSelect -ExecCmds="py <repo>/Tools/Forge/shoot_body_glow.py"
Shots land in Saved/Screenshots/WindowsEditor in LOOKS order (Saved/BodyGlow/order.txt).
"""
import math
import os
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "BodyGlow")
os.makedirs(OUT, exist_ok=True)
MAT = "/Game/EFP/Materials/M_EFP_BodyGlow"
BODIES = ("SK_Grandma", "SK_RyuPerf")
C = lambda r, g, b: unreal.LinearColor(r, g, b, 1.0)
GREEN, BLUE, PURPLE = C(0.05, 1.0, 0.12), C(0.05, 0.3, 1.0), C(0.55, 0.05, 1.0)
WHITE, DARK = C(1, 1, 1), C(0.02, 0.02, 0.02)
YELLOW = C(1.0, 0.85, 0.35)
# (label, colour A, colour B, split, radius cm, intensity, fill) - after the user's reference video (2026-11-27): a
# faint tint over the body and a thin bright rim hugging it
# 11-27 later: the anime aura - a band ~16 cm wide, reaching 1.6x further up, its grain flowing up (RADIUS/UP/SPEED below)
RADIUS, UP, SPEED = float(os.environ.get("EFP_GLOW_RADIUS", "16")), float(os.environ.get("EFP_GLOW_UP", "1.6")), float(os.environ.get("EFP_GLOW_SPEED", "1.2"))
RED = C(1.0, 0.06, 0.03)
LOOKS = [("ref_yellow", YELLOW, YELLOW, 0.0, RADIUS, 1.2, 0.25),
         ("p1_green", GREEN, GREEN, 0.0, RADIUS, 1.2, 0.25),
         ("p2_inner_outer", GREEN, BLUE, 0.0, RADIUS, 1.2, 0.25),
         ("p4_inner_outer", BLUE, PURPLE, 0.0, RADIUS, 1.2, 0.25),
         ("p7_red", RED, RED, 0.0, RADIUS, 1.2, 0.25),
         ("p10_white_dark", WHITE, DARK, 0.0, RADIUS, 1.2, 0.25)]
# EFP_GLOW_LEVELS=1: the kick's +1..+10 (a copy of FEFPTuning AuraColour1/2 and AuraGlow*At - keep in step):
# (label, A, B, split, width cm, intensity, fill, up, waver, flow speed)
ORANGE = C(1.0, 0.35, 0.02)
GOLD = C(1.0, 0.75, 0.05)  # +10 (the user, 2026-11-27: 빛나는 노랑)
# EFP_GLOW_SPLIT: 1 = an even level's colours feet to head (default), 0 = close to the body / further out
SPLIT = float(os.environ.get("EFP_GLOW_SPLIT", "1"))
LEVEL_A = [GREEN, GREEN, BLUE, BLUE, PURPLE, PURPLE, RED, RED, ORANGE, GOLD]
LEVEL_B = [GREEN, BLUE, BLUE, PURPLE, PURPLE, RED, RED, ORANGE, ORANGE, GOLD]
LEVEL_W = [3, 6, 9, 12, 15, 18, 21, 25, 30, 36]
LEVEL_UP = [1.0, 1.05, 1.15, 1.3, 1.45, 1.6, 1.8, 2.0, 2.3, 2.6]
LEVEL_I = [0.4, 0.58, 0.75, 0.9, 1.05, 1.2, 1.4, 1.6, 1.85, 2.1]
LEVEL_WV = [0, 0, 0, 0, 0.3, 0.5, 0.65, 0.8, 0.9, 1.0]
LEVEL_SP = [0, 0, 0, 0, 0.8, 0.9, 1.0, 1.1, 1.2, 1.3]
if os.environ.get("EFP_GLOW_LEVELS"):
    LOOKS = [("lv%02d" % (i + 1), LEVEL_A[i], LEVEL_B[i], SPLIT, LEVEL_W[i], LEVEL_I[i], 0.25, LEVEL_UP[i], LEVEL_WV[i], LEVEL_SP[i]) for i in range(10)]
# EFP_GLOW_HOLD=s: each look held s seconds (for a screen recording of the motion); times go to the log
HOLD = float(os.environ.get("EFP_GLOW_HOLD", "0"))
# EFP_GLOW_FILM=n: n shots of each look, one every other frame - run with -benchmark -fps=30 so game time steps 1/30 s a
# frame however slow the shots are (a 15 fps film at true speed)
FILM = int(os.environ.get("EFP_GLOW_FILM", "0"))
if FILM:
    LOOKS = [l for l in LOOKS if l[0] in ("ref_yellow", "p2_inner_outer", "p7_red", "p10_white_dark", "lv01", "lv05", "lv08", "lv10")]
# EFP_GLOW_BURST=n: n shots of the reference-yellow and the +2 look each, back to back (the rising light's motion)
BURST = int(os.environ.get("EFP_GLOW_BURST", "0"))
if BURST:
    LOOKS = [("burst_yellow_%02d" % i,) + LOOKS[0][1:] for i in range(BURST)] + [("burst_p2_%02d" % i,) + LOOKS[2][1:] for i in range(BURST)]
log = open(os.path.join(OUT, "shoot.log"), "w")
state = {"t": 0.0, "i": -1, "phase": "wait", "wait": 1.0, "pc": None, "bodies": [], "mid": None, "handle": None}


def say(s):
    log.write(str(s) + "\n")
    log.flush()


def find():
    state["bodies"] = []
    for p in unreal.ObjectIterator(unreal.PlayerController):
        if p.get_world() and p.get_world().get_name() == "EFP_Main":
            state["pc"] = p
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        if c.get_world() and c.get_world().get_name() == "EFP_Main":
            m = c.get_skeletal_mesh_asset()
            if m and m.get_name() in BODIES and c.is_visible():
                state["bodies"].append(c)
    return state["pc"] is not None and len(state["bodies"]) >= len(BODIES)


def setup():
    vol = None
    for v in unreal.ObjectIterator(unreal.PostProcessVolume):
        if v.get_world() and v.get_world().get_name() == "EFP_Main" and "Readability" in v.get_name():
            vol = v
    if vol is None:
        say("no volume")
        return False
    mid = unreal.MaterialLibrary.create_dynamic_material_instance(state["pc"], unreal.load_asset(MAT))
    s = vol.get_editor_property("settings")
    wb = s.get_editor_property("weighted_blendables")
    arr = list(wb.get_editor_property("array"))
    b = unreal.WeightedBlendable()
    b.set_editor_property("weight", 1.0)
    b.set_editor_property("object", mid)
    arr.append(b)
    wb.set_editor_property("array", arr)
    s.set_editor_property("weighted_blendables", wb)
    vol.set_editor_property("settings", s)
    state["mid"] = mid
    for body in state["bodies"]:
        body.set_custom_depth_stencil_value(body.get_editor_property("custom_depth_stencil_value") | 64)
    return True


def dress(look):
    label, a, b, split, radius_cm, intensity, fill = look[:7]
    up, waver, speed = look[7:] if len(look) > 7 else (UP, 1.0, SPEED)
    mid, pc = state["mid"], state["pc"]
    cam = pc.player_camera_manager
    dist = sum((cam.get_camera_location() - x.get_world_location()).length() for x in state["bodies"]) / len(state["bodies"])
    tan_v = math.tan(math.radians(cam.get_fov_angle() * 0.5)) / (16.0 / 9.0)
    mid.set_scalar_parameter_value("Radius", radius_cm / (2.0 * dist * tan_v))
    mid.set_scalar_parameter_value("Up", up)
    mid.set_scalar_parameter_value("Waver", waver)
    mid.set_scalar_parameter_value("RiseSpeed", speed)
    mid.set_scalar_parameter_value("Fill", fill)
    mid.set_scalar_parameter_value("Intensity", intensity)
    mid.set_scalar_parameter_value("Split", split)
    mid.set_scalar_parameter_value("SplitBlend", 0.16)
    # the bodies' span on screen, feet to head (as UEFPWeaponAura does for the one in play)
    vw, vh = pc.get_viewport_size()
    tops, bottoms = [], []
    for x in state["bodies"]:
        o, e, _ = unreal.SystemLibrary.get_component_bounds(x)
        for z, out in ((e.z, tops), (-e.z, bottoms)):
            r = unreal.GameplayStatics.project_world_to_screen(pc, o + unreal.Vector(0, 0, z), False)
            s = r[1] if isinstance(r, tuple) else r
            if s is not None and vh:
                out.append(s.y / vh)
    if tops and bottoms:
        mid.set_scalar_parameter_value("Top", sum(tops) / len(tops))
        mid.set_scalar_parameter_value("Bottom", sum(bottoms) / len(bottoms))
        say("span %.3f .. %.3f" % (sum(tops) / len(tops), sum(bottoms) / len(bottoms)))
    mid.set_vector_parameter_value("ColorA", a)
    mid.set_vector_parameter_value("ColorB", b)
    say("%s (distance %.0f cm) at %.2f" % (label, dist, state["t"]))


def step(dt):
    state["t"] += dt
    state["wait"] -= dt
    if state["wait"] > 0:
        return
    if not state.get("unthrottled"):
        for p in unreal.ObjectIterator(unreal.PlayerController):
            if p.get_world():
                unreal.SystemLibrary.execute_console_command(p, "t.IdleWhenNotForeground 0")
                state["unthrottled"] = True
                break
    if state["phase"] == "wait":
        if state["t"] < 8.0 or not find() or not setup():
            state["wait"] = 0.5
            return
        dress(LOOKS[0])
        state["phase"] = "next"
        state["wait"] = 10.0  # (the new shader compiles)
        return
    if state["phase"] == "next":
        state["i"] += 1
        if state["i"] >= len(LOOKS):
            say("done")
            log.close()
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_game(state["pc"], state["pc"], unreal.QuitPreference.QUIT, False)
            return
        dress(LOOKS[state["i"]])
        if HOLD:
            state["wait"] = HOLD
            return
        if FILM:
            state["phase"], state["n"], state["wait"] = "film", 0, 1.0
            return
        state["phase"] = "shoot"
        state["wait"] = 0.05 if BURST and state["i"] % BURST else 1.0
        return
    if state["phase"] == "film":
        state["n"] += 1
        if state["n"] % 2 == 0:
            unreal.SystemLibrary.execute_console_command(state["pc"], "HighResShot 1")
        if state["n"] >= FILM * 2:
            state["phase"], state["wait"] = "next", 0.5
        return
    if state["phase"] == "shoot":
        unreal.SystemLibrary.execute_console_command(state["pc"], "HighResShot 1")
        state["phase"] = "next"
        state["wait"] = 0.07 if BURST else 1.0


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


with open(os.path.join(OUT, "order.txt"), "w") as f:
    f.write("\n".join(l[0] for l in LOOKS))
state["handle"] = unreal.register_slate_post_tick_callback(tick)
