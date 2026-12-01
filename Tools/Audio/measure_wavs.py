# Measures the WAVs export_clank_candidates.py wrote: length, when the peak comes, how fast it dies, where its
# energy sits (spectral centroid, share under 300 Hz / over 3 kHz) and its strongest partials. Needs numpy.
#   python Tools/Audio/measure_wavs.py Saved/ForgeStrike/wav
import sys, os, wave
import numpy as np

folder = sys.argv[1]
for name in sorted(os.listdir(folder)):
    if not name.lower().endswith(".wav"):
        continue
    with wave.open(os.path.join(folder, name), "rb") as w:
        rate, ch, width, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
        raw = w.readframes(n)
    x = np.frombuffer(raw, dtype={1: np.uint8, 2: np.int16, 4: np.int32}[width]).astype(np.float64)
    if width == 1:
        x -= 128.0
    x = x.reshape(-1, ch).mean(axis=1)
    x /= max(1e-9, np.abs(x).max())
    env = np.abs(x)
    peak = int(env.argmax())
    # time for the envelope (10 ms max) to fall 20 dB under its peak
    hop = max(1, rate // 100)
    e = np.array([env[i:i + hop].max() for i in range(0, len(env), hop)])
    after = e[e.argmax():]
    under = np.nonzero(after < 0.1)[0]
    t20 = (under[0] * hop / rate) if len(under) else float("nan")
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    freq = np.fft.rfftfreq(len(x), 1.0 / rate)
    total = spec.sum()
    centroid = (spec * freq).sum() / total
    low = spec[freq < 300].sum() / total
    high = spec[freq > 3000].sum() / total
    # strongest partials (peaks at least 80 Hz apart)
    order = np.argsort(spec)[::-1]
    parts = []
    for i in order:
        if all(abs(freq[i] - p) > 80 for p in parts):
            parts.append(freq[i])
        if len(parts) == 4:
            break
    print("%-28s %5.2fs %dch %dHz  peak@%4.0fms  -20dB in %4.0fms  centroid %5.0fHz  <300Hz %4.1f%%  >3kHz %4.1f%%  partials %s"
          % (name, len(x) / rate, ch, rate, 1000.0 * peak / rate, 1000.0 * t20, centroid, 100 * low, 100 * high,
             " ".join("%.0f" % p for p in parts)))
