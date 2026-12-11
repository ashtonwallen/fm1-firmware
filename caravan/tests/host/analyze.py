# Look at rendered WAVs: band energies, spectral centroid over time, and a spectrogram sheet (one row a file).
#   uv run --no-project --with numpy --with matplotlib python -I analyze.py OUT.png a.wav b.wav ...
import sys, wave
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

def load(p):
    w = wave.open(p, "rb")
    n = w.getnframes()
    x = np.frombuffer(w.readframes(n), dtype=np.int16).reshape(-1, 2).astype(np.float32) / 32768.0
    return x, w.getframerate()

out = sys.argv[1]
files = sys.argv[2:]
fig, axes = plt.subplots(len(files), 1, figsize=(12, 2.3 * len(files)))
if len(files) == 1:
    axes = [axes]
bands = [(20, 120), (120, 500), (500, 2000), (2000, 8000), (8000, 20000)]
for ax, p in zip(axes, files):
    x, sr = load(p)
    m = x.mean(axis=1)
    spec = np.abs(np.fft.rfft(m * np.hanning(len(m))))
    f = np.fft.rfftfreq(len(m), 1 / sr)
    e = [float((spec[(f >= a) & (f < b)] ** 2).sum()) for a, b in bands]
    tot = sum(e) + 1e-20
    cen = float((f * spec ** 2).sum() / (spec ** 2).sum())
    # centroid per second
    hop = sr
    cs = []
    for i in range(0, len(m) - hop, hop):
        s = np.abs(np.fft.rfft(m[i:i + hop] * np.hanning(hop)))
        ff = np.fft.rfftfreq(hop, 1 / sr)
        cs.append(float((ff * s ** 2).sum() / ((s ** 2).sum() + 1e-20)))
    rms = 20 * np.log10(np.sqrt((m ** 2).mean()) + 1e-12)
    print(f"{p.split('/')[-1]:28s} rms {rms:6.1f}  centroid {cen:6.0f} Hz (per s {min(cs):.0f}..{max(cs):.0f})  bands "
          + " ".join(f"{100 * v / tot:4.1f}%" for v in e))
    ax.specgram(m, NFFT=2048, Fs=sr, noverlap=1024, cmap="magma", vmin=-120, vmax=-20)
    ax.set_ylim(0, 6000)
    ax.set_title(p.split("/")[-1], fontsize=8)
    ax.tick_params(labelsize=6)
plt.tight_layout()
plt.savefig(out, dpi=70)
