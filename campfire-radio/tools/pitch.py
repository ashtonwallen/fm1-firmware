# Reads a WAV of one struck note: its pitch (autocorrelation, refined) against the expected MIDI note, and its decay.
import sys, wave, struct, math
path, midi = sys.argv[1], int(sys.argv[2])
w = wave.open(path)
n = w.getnframes()
raw = w.readframes(n)
x = [struct.unpack_from('<h', raw, 4 * i)[0] / 32768.0 for i in range(n)]
sr = w.getframerate()
start = next(i for i, v in enumerate(x) if abs(v) > 0.01)
seg = x[start + 4410:start + 4410 + 8192]
f_exp = 440.0 * 2 ** ((midi - 69) / 12)
best, bl = -1e9, 0
lo, hi = int(sr / (f_exp * 1.1)), int(sr / (f_exp * 0.9))
for lag in range(lo, hi + 1):
    s = sum(seg[i] * seg[i + lag] for i in range(len(seg) - hi))
    if s > best:
        best, bl = s, lag
def ac(l):
    return sum(seg[i] * seg[i + l] for i in range(len(seg) - hi - 1))
a, b, c = ac(bl - 1), ac(bl), ac(bl + 1)
d = 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else 0
f = sr / (bl + d)
cents = 1200 * math.log2(f / f_exp)
def rms(i0, i1):
    s = x[i0:i1]
    return 20 * math.log10(math.sqrt(sum(v * v for v in s) / len(s)) + 1e-12)
print(f"note {midi}: {f:.2f} Hz, expected {f_exp:.2f}, {cents:+.1f} cents; level 0.1 s {rms(start, start + 4410):.1f} dB, 1 s {rms(start + 44100, start + 48510):.1f} dB, 2.5 s {rms(start + 110250, start + 114660):.1f} dB")
