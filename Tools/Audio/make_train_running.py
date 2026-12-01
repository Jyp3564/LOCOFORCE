"""The title film's train running sound (2026-11-25): a steam train under way, made here (the project had no train
recording), as a seamless 2.4 s loop -> SourceArt/Audio/train_running.wav -> /Game/EFP/Audio/SW_TrainRunning (looping).

  steam chuffs  5 a second, accented strong-weak-strong-weak (noise, band-passed, sharp attack, short decay)
  rail joints   a clickety-clack pair every 0.6 s (dull knocks: low-passed noise)
  rumble        low brown noise swelling with the chuffs

AEFPTitleScene plays it 2D, looped, its pitch following the train's speed. Replace the wav with a real recording any time
(same path, then rerun the import part) - nothing else depends on how it was made.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Audio/make_train_running.py" -unattended -nosplash -nullrhi

(Or plain Python for the wav alone: python make_train_running.py wavonly)
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 44100
LOOP = 2.4
N = int(RATE * LOOP)
random.seed(7)


def one_pole_lp(xs, hz):
    a = math.exp(-2.0 * math.pi * hz / RATE)
    y, out = 0.0, []
    for x in xs:
        y = (1.0 - a) * x + a * y
        out.append(y)
    return out


def one_pole_hp(xs, hz):
    lp = one_pole_lp(xs, hz)
    return [x - l for x, l in zip(xs, lp)]


def noise(n):
    return [random.uniform(-1.0, 1.0) for _ in range(n)]


def add_event(buf, start, samples):
    """Adds samples at start, wrapping round the loop."""
    for i, s in enumerate(samples):
        buf[(start + i) % N] += s


def chuff(strength):
    length = int(0.32 * RATE)
    hi = one_pole_hp(one_pole_lp(noise(length), 2400.0), 260.0)
    lo = one_pole_lp(noise(length), 520.0)
    out = []
    for i in range(length):
        t = i / RATE
        attack = min(1.0, t / 0.006)
        out.append(strength * attack * (0.9 * hi[i] * math.exp(-t / 0.07) + 1.6 * lo[i] * math.exp(-t / 0.11)))
    return out


def click(strength):
    # a dull knock of wheel on rail joint: low-passed noise only (2026-11-25: the first version rang with sine tones -
    # 640 / 1780 / 3120 Hz - which the user heard as a strange sound beside the train)
    length = int(0.07 * RATE)
    knock = one_pole_lp(noise(length), 700.0)
    return [strength * 2.2 * knock[i] * math.exp(-(i / RATE) / 0.016) for i in range(length)]


def make():
    buf = [0.0] * N
    # chuffs
    accents = [1.0, 0.55, 0.8, 0.5]
    for k in range(int(LOOP * 5)):
        add_event(buf, int(k * 0.2 * RATE + random.uniform(-0.004, 0.004) * RATE), chuff(0.55 * accents[k % 4]))
    # rail joints: clickety-clack
    for k in range(int(LOOP / 0.6)):
        t0 = k * 0.6 + 0.05
        add_event(buf, int(t0 * RATE), click(0.32))
        add_event(buf, int((t0 + 0.09) * RATE), click(0.26))
    # the rumble, made a little longer and crossfaded end into start so the loop has no seam
    extra = int(0.2 * RATE)
    total = N + extra
    brown, b = [], 0.0
    for x in noise(total):
        b = 0.995 * b + 0.05 * x
        brown.append(b)
    rumble = one_pole_lp(brown, 130.0)
    bed = []
    for i in range(total):
        t = i / RATE
        swell = 0.75 + 0.25 * math.cos(2 * math.pi * 5.0 * t)
        bed.append(1.6 * rumble[i] * swell)  # (no hiss, no hum: only the train)
    for i in range(extra):
        w = i / extra
        bed[i] = bed[i] * w + bed[N + i] * (1.0 - w)
    for i in range(N):
        buf[i] += bed[i]
    peak = max(abs(x) for x in buf) or 1.0
    return [x / peak * 0.85 for x in buf]


def write_wav(path):
    samples = make()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767)) for s in samples))


here = os.path.dirname(os.path.abspath(__file__))
WAV = os.path.normpath(os.path.join(here, "..", "..", "SourceArt", "Audio", "train_running.wav"))
write_wav(WAV)
print("wrote", WAV)

if "wavonly" not in sys.argv[1:]:
    import unreal

    task = unreal.AssetImportTask()
    task.filename = WAV
    task.destination_path = "/Game/EFP/Audio"
    task.destination_name = "SW_TrainRunning"
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sw = unreal.load_asset("/Game/EFP/Audio/SW_TrainRunning")
    sw.set_editor_property("looping", True)
    unreal.EditorAssetLibrary.save_asset(sw.get_path_name())
    with open(unreal.Paths.project_saved_dir() + "make_train_running.log", "w") as f:
        f.write("imported %s (%.2f s, looping %s)\n" % (sw.get_path_name(), sw.get_editor_property("duration"), sw.get_editor_property("looping")))
