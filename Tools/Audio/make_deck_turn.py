"""The launch deck's turntable (2026-12-03, the user: "점프대가 회전할 때 중장비가 회전하는 소리 추가할 것"), made here
(the project has no machinery recording), then imported to /Game/EFP/Audio:

  SW_DeckTurn       a 3 s seamless loop of a heavy slewing drive: a low geared motor (46 Hz and its harmonics, beating
                    with the gear mesh), a gear whine over it, the teeth ticking and a ratchet clank every 0.75 s, the
                    bearing's rumble. AEFPLaunchRail::SetTurnMotor plays it while the deck turns, louder and higher
                    the faster it goes.
  SW_DeckTurnStart  the knock of the drive taking up the weight ("철컥"), a little hydraulic hiss.
  SW_DeckTurnStop   the deck locking in place: a heavy thud and a ringing clank, then the air let out ("치익").

The wavs go to SourceArt/Audio. Replace any of them with a real recording at the same path and rerun.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Audio/make_deck_turn.py" -unattended -nosplash -nullrhi

(Or in a running editor: py "<repo>/Tools/Audio/make_deck_turn.py"; or the wavs alone: python make_deck_turn.py wavonly)
"""
import math
import os
import random
import sys
import wave
from array import array

RATE = 44100
random.seed(23)

here = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(here, "..", "..", "SourceArt", "Audio"))
TAU = 2.0 * math.pi


def lp(xs, hz):
    a = math.exp(-TAU * hz / RATE)
    y, out = 0.0, []
    for x in xs:
        y = (1.0 - a) * x + a * y
        out.append(y)
    return out


def hp(xs, hz):
    return [x - l for x, l in zip(xs, lp(xs, hz))]


def noise(n):
    return [random.uniform(-1.0, 1.0) for _ in range(n)]


def add(dst, src, at=0, gain=1.0):
    for i, s in enumerate(src):
        j = at + i
        if 0 <= j < len(dst):
            dst[j] += s * gain


def metal(dur, partials, decay, amp=1.0):
    """A struck piece of steel: inharmonic partials, each dying away (higher ones faster), a click on top."""
    n = int(dur * RATE)
    out = [0.0] * n
    for k, f in enumerate(partials):
        d = decay / (1.0 + 0.6 * k)
        g = amp / (1.0 + 0.5 * k)
        ph = random.uniform(0, TAU)
        for i in range(n):
            t = i / RATE
            out[i] += g * math.exp(-t / d) * math.sin(TAU * f * t + ph)
    click = hp(noise(int(0.006 * RATE)), 1500)
    for i, c in enumerate(click):
        out[i] += c * amp * 0.6 * (1.0 - i / len(click))
    return out


def thud(dur, f0, f1, decay, amp=1.0):
    """A heavy low knock, its pitch falling from f0 to f1, with a body of low noise."""
    n = int(dur * RATE)
    body = lp(noise(n), 300)
    out, ph = [0.0] * n, 0.0
    for i in range(n):
        t = i / RATE
        f = f1 + (f0 - f1) * math.exp(-t / 0.05)
        ph += TAU * f / RATE
        e = math.exp(-t / decay)
        out[i] = amp * e * (math.sin(ph) + 1.4 * body[i] * math.exp(-t / (decay * 0.4)))
    return out


def hiss(dur, lo, hi, attack, release, amp):
    n = int(dur * RATE)
    band = lp(hp(noise(n), lo), hi)
    out = [0.0] * n
    for i in range(n):
        t = i / RATE
        env = min(1.0, t / attack) * math.exp(-max(0.0, t - attack) / release)
        out[i] = band[i] * env * amp
    return out


def seam(buf, n, fade):
    out = buf[:n]
    for i in range(fade):
        t = i / fade
        out[i] = out[i] * math.sin(0.5 * math.pi * t) + buf[n + i] * math.cos(0.5 * math.pi * t)
    return out


def normalise(xs, peak_to=0.85):
    peak = max(abs(x) for x in xs) or 1.0
    return [x / peak * peak_to for x in xs]


def write_mono(path, xs):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(array("h", (int(max(-1.0, min(1.0, s)) * 32767) for s in xs)).tobytes())


def deck_turn():
    loop, fade = 3.0, 0.3
    n, nf = int(loop * RATE), int(fade * RATE)
    total = n + nf
    out = [0.0] * total
    # the motor: 46 Hz and 8 harmonics, beating with the gear mesh (11 Hz) and a slow labour (0.67 Hz: whole in 3 s)
    f0 = 46.0
    phases = [random.uniform(0, TAU) for _ in range(9)]
    for i in range(total):
        t = i / RATE
        m = 1.0 + 0.18 * math.sin(TAU * 11.0 * t) + 0.08 * math.sin(TAU * (2.0 / 3.0) * t)
        s = 0.0
        for k in range(1, 9):
            s += math.sin(TAU * k * f0 * t + phases[k]) / (k ** 0.8)
        # the gear whine riding over it
        w = 0.10 * math.sin(TAU * 312.0 * t + 0.4 * math.sin(TAU * 1.0 * t)) + 0.04 * math.sin(TAU * 624.0 * t)
        out[i] = 0.32 * s * m + w
    # the bearing's rumble
    add(out, lp(lp(noise(total), 90), 90), gain=2.2)
    add(out, lp(hp(noise(total), 200), 900), gain=0.06)
    # the teeth ticking, 9 a second, a little uneven
    t = 0.0
    while t < loop + fade:
        add(out, metal(0.05, [930.0, 1870.0, 3120.0], 0.012, 0.10 * random.uniform(0.7, 1.1)), int(t * RATE))
        t += 1.0 / 9.0 * random.uniform(0.94, 1.06)
    # a ratchet clank every 0.75 s (4 to the loop)
    for c in range(5):
        at = int((0.2 + 0.75 * c) * RATE)
        add(out, metal(0.3, [520.0, 1340.0, 2470.0, 3900.0], 0.09, 0.28 * random.uniform(0.85, 1.0)), at)
        add(out, thud(0.25, 140.0, 85.0, 0.06, 0.35), at)
    return normalise(seam(out, n, nf), 0.8)


def deck_turn_start():
    n = int(0.9 * RATE)
    out = [0.0] * n
    add(out, thud(0.6, 95.0, 55.0, 0.16, 1.0), 0)
    add(out, metal(0.5, [330.0, 870.0, 1610.0, 2950.0], 0.14, 0.5), 0)
    add(out, metal(0.35, [410.0, 1020.0, 2240.0], 0.08, 0.3), int(0.11 * RATE))
    add(out, hiss(0.6, 1800.0, 6000.0, 0.08, 0.18, 0.12), int(0.04 * RATE))
    return normalise(out, 0.85)


def deck_turn_stop():
    n = int(1.4 * RATE)
    out = [0.0] * n
    add(out, thud(0.9, 80.0, 42.0, 0.24, 1.2), 0)
    add(out, metal(1.0, [290.0, 745.0, 1390.0, 2310.0, 3480.0], 0.3, 0.6), 0)
    add(out, metal(0.4, [520.0, 1340.0, 2470.0], 0.07, 0.25), int(0.07 * RATE))
    # the air let out
    add(out, hiss(1.1, 2500.0, 9000.0, 0.05, 0.35, 0.25), int(0.18 * RATE))
    return normalise(out, 0.9)


WAVS = {
    "SW_DeckTurn": os.path.join(OUT, "SW_DeckTurn.wav"),
    "SW_DeckTurnStart": os.path.join(OUT, "SW_DeckTurnStart.wav"),
    "SW_DeckTurnStop": os.path.join(OUT, "SW_DeckTurnStop.wav"),
}
LOOPING = {"SW_DeckTurn": True, "SW_DeckTurnStart": False, "SW_DeckTurnStop": False}

os.makedirs(OUT, exist_ok=True)
if "importonly" not in sys.argv[1:]:
    write_mono(WAVS["SW_DeckTurn"], deck_turn())
    write_mono(WAVS["SW_DeckTurnStart"], deck_turn_start())
    write_mono(WAVS["SW_DeckTurnStop"], deck_turn_stop())
    print("wrote", WAVS)

if "wavonly" not in sys.argv[1:]:
    import unreal

    lines = []
    for name, wav in WAVS.items():
        task = unreal.AssetImportTask()
        task.filename = wav
        task.destination_path = "/Game/EFP/Audio"
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sw = unreal.load_asset("/Game/EFP/Audio/" + name)
        sw.set_editor_property("looping", LOOPING[name])
        unreal.EditorAssetLibrary.save_asset(sw.get_path_name())
        lines.append("imported %s (%.2f s, looping %s)" % (sw.get_path_name(), sw.get_editor_property("duration"), sw.get_editor_property("looping")))
    with open(unreal.Paths.project_saved_dir() + "make_deck_turn.log", "w") as f:
        f.write("\n".join(lines) + "\n")
