"""Sounds for the 2026-12-03 sound pass (the user's list), made here or cut from the user's recording, then imported:

  SW_FlightWind    a skydiving wind roar (the user: like jumping out of the plane in a battle-royale drop) - a 6 s
                   seamless loop: a low roar (brown noise), a gusting mid band with a cloth-flutter buffet, a thin hiss.
                   AEFPPlayer plays it in the air, louder and higher the faster the trooper goes.
  SW_GaugeCharge   the timing gauge swinging after the first Space - a 2 s seamless loop of a soft charged tone
                   (two detuned voices, a few harmonics, a faint shimmer); AEFPPlayer bends its pitch with the gauge.
  SW_SeaWaves      the user's recording (Downloads/atmo-sea-moderate-baltic-sea-waves-01.wav, 48 kHz 24-bit stereo)
                   cut to a 90 s loop with a 4 s crossfade seam, 16-bit; the island stages' ambience (AEFPGameMode).

The wavs go to SourceArt/Audio. Replace any of them with a real recording at the same path and rerun - nothing else
depends on how they were made.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Audio/make_flight_sounds.py" -unattended -nosplash -nullrhi

(Or the engine's own python for the wavs alone: python make_flight_sounds.py wavonly)
"""
import math
import os
import random
import struct
import sys
import wave
from array import array

RATE = 44100
random.seed(11)

here = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(here, "..", "..", "SourceArt", "Audio"))
SEA_SRC = os.path.join(os.path.expanduser("~"), "Downloads", "atmo-sea-moderate-baltic-sea-waves-01.wav")


def lp(xs, hz):
    a = math.exp(-2.0 * math.pi * hz / RATE)
    y, out = 0.0, []
    for x in xs:
        y = (1.0 - a) * x + a * y
        out.append(y)
    return out


def hp(xs, hz):
    return [x - l for x, l in zip(xs, lp(xs, hz))]


def seam(buf, n, fade):
    """buf holds n + fade samples: the tail past n is crossfaded into the start, so the n-sample loop has no seam."""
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


def flight_wind():
    loop = 6.0
    n = int(RATE * loop)
    fade = int(RATE * 0.8)
    m = n + fade
    white = [random.uniform(-1.0, 1.0) for _ in range(m)]
    # the roar: leaky-integrated noise, low-passed
    brown, y = [], 0.0
    for x in white:
        y = 0.985 * y + 0.12 * x
        brown.append(y)
    roar = lp(lp(brown, 420.0), 650.0)
    # the rushing mid band
    white2 = [random.uniform(-1.0, 1.0) for _ in range(m)]
    mid = lp(lp(hp(white2, 320.0), 2200.0), 2600.0)
    # the hiss on top
    white3 = [random.uniform(-1.0, 1.0) for _ in range(m)]
    hiss = hp(hp(white3, 3500.0), 3500.0)
    out = []
    for i in range(m):
        t = i / RATE
        # gusts: slow swells whose periods divide the loop (k / 6 Hz), so they repeat seamlessly
        gust = 0.72 + 0.14 * math.sin(2 * math.pi * t * (1 / 6.0) + 0.4) + 0.09 * math.sin(2 * math.pi * t * (2 / 6.0) + 1.9) \
            + 0.05 * math.sin(2 * math.pi * t * (5 / 6.0) + 0.7)
        # the buffet: clothes flapping in the stream, a fast uneven flutter on the mid band
        flutter = 1.0 + 0.22 * math.sin(2 * math.pi * t * 11.0) * (0.6 + 0.4 * math.sin(2 * math.pi * t * (3 / 6.0))) \
            + 0.12 * math.sin(2 * math.pi * t * 17.0 + 1.3)
        out.append(roar[i] * 2.6 * gust + mid[i] * 0.55 * gust * flutter + hiss[i] * 0.07 * gust)
    return normalise(seam(out, n, fade), 0.8)


def gauge_charge():
    loop = 2.0
    n = int(RATE * loop)
    # 220 and 221.5 Hz beat 1.5 times a second: 3 beats in the loop, both whole cycles - it loops by itself
    # (the shimmer's noise isn't periodic: its own tail crossfaded into its start)
    fade = 4096
    shimmer = seam(hp([random.uniform(-1.0, 1.0) for _ in range(n + fade)], 4000.0), n, fade)
    out = []
    for i in range(n):
        t = i / RATE
        v = 0.0
        for f, a in ((220.0, 1.0), (221.5, 0.8)):
            v += a * (math.sin(2 * math.pi * f * t) + 0.32 * math.sin(2 * math.pi * 2 * f * t) + 0.12 * math.sin(2 * math.pi * 3 * f * t)
                      + 0.05 * math.sin(2 * math.pi * 5 * f * t))
        pulse = 0.85 + 0.15 * math.sin(2 * math.pi * 6.0 * t)  # a slight throb (12 cycles in the loop)
        out.append(v * pulse + shimmer[i] * 0.06 * (0.6 + 0.4 * math.sin(2 * math.pi * 1.5 * t)))
    return normalise(out, 0.7)


def sea_loop(path_out):
    """The user's recording: 24-bit stereo -> 16-bit, 90 s with the next 4 s crossfaded into its start."""
    with open(SEA_SRC, "rb") as f:
        d = f.read()
    i = 12
    fmt = data = None
    while i < len(d) - 8:
        cid = d[i:i + 4]
        size = struct.unpack("<I", d[i + 4:i + 8])[0]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", d[i + 8:i + 24])
        if cid == b"data":
            data = d[i + 8:i + 8 + size]
            break
        i += 8 + size + (size & 1)
    _, ch, rate, _, _, bits = fmt
    assert bits == 24 and ch == 2, fmt
    pcm = bytearray(len(data) // 3 * 2)
    pcm[0::2] = data[1::3]
    pcm[1::2] = data[2::3]
    s = array("h")
    s.frombytes(bytes(pcm))
    # skip the first 5 s (the take's start), keep 90 s, crossfade the following 4 s into its start
    start = 5 * rate * ch
    n = 90 * rate * ch
    fade = 4 * rate * ch
    loop = s[start:start + n]
    tail = s[start + n:start + n + fade]
    for k in range(0, fade, ch):
        t = k / fade
        a, b = math.sin(0.5 * math.pi * t), math.cos(0.5 * math.pi * t)
        for c in range(ch):
            loop[k + c] = int(max(-32768, min(32767, loop[k + c] * a + tail[k + c] * b)))
    with wave.open(path_out, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(loop.tobytes())


os.makedirs(OUT, exist_ok=True)
WAVS = {
    "SW_FlightWind": os.path.join(OUT, "flight_wind.wav"),
    "SW_GaugeCharge": os.path.join(OUT, "gauge_charge.wav"),
    "SW_SeaWaves": os.path.join(OUT, "sea_waves.wav"),
}
write_mono(WAVS["SW_FlightWind"], flight_wind())
write_mono(WAVS["SW_GaugeCharge"], gauge_charge())
if os.path.exists(SEA_SRC):
    sea_loop(WAVS["SW_SeaWaves"])
print("wrote", WAVS)

if "wavonly" not in sys.argv[1:]:
    import unreal

    lines = []
    for name, wav in WAVS.items():
        if not os.path.exists(wav):
            lines.append("missing %s" % wav)
            continue
        task = unreal.AssetImportTask()
        task.filename = wav
        task.destination_path = "/Game/EFP/Audio"
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sw = unreal.load_asset("/Game/EFP/Audio/" + name)
        sw.set_editor_property("looping", True)
        unreal.EditorAssetLibrary.save_asset(sw.get_path_name())
        lines.append("imported %s (%.2f s, looping %s)" % (sw.get_path_name(), sw.get_editor_property("duration"), sw.get_editor_property("looping")))
    with open(unreal.Paths.project_saved_dir() + "make_flight_sounds.log", "w") as f:
        f.write("\n".join(lines) + "\n")
