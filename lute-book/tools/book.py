# SPDX-License-Identifier: MPL-2.0
# LUTE BOOK: ashtonwallen, 2026
"""Realises tools/book_src.py: fills the voices left open by the rules of the style (no parallel fifths or octaves, a
fourth prepared and resolved, leading notes that rise, each voice in its place), gives them suspensions and passing
notes, checks everything and writes app/dsp/book.h.
  python tools/book.py [--print NAME...] [--out FILE]"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from book_src import STRAINS

LEN = {"w": 16, "h": 8, "q": 4, "e": 2, "s": 1}
SC = {"min": [0, 2, 3, 5, 7, 8, 10], "maj": [0, 2, 4, 5, 7, 9, 11]}
BASE = {"S": 67, "A": 67, "T": 55, "B": 43}
ROOT = {"min": {"i": (0, "m"), "I": (0, "M"), "ii": (2, "d"), "II": (2, "M"), "III": (3, "M"), "iv": (5, "m"),
                "IV": (5, "M"), "v": (7, "m"), "V": (7, "M"), "VI": (8, "M"), "VII": (10, "M")},
        "maj": {"I": (0, "M"), "ii": (2, "m"), "II": (2, "M"), "iii": (4, "m"), "III": (4, "M"), "IV": (5, "M"),
                "V": (7, "M"), "vi": (9, "m"), "VI": (9, "M"), "VII": (10, "M")}}
TY = {"M": (0, 4, 7), "m": (0, 3, 7), "d": (0, 3, 6), "4": (0, 5, 7)}
VN = "SATB"
problems = []


def length(s):
    n = LEN[s[0]]
    return n * 3 // 2 if s.endswith(".") else n


def voice(txt, v, mode, bar, total, name):
    """-> [(t, dur, pitch or None (rest) or '?')], checked against the bar lines"""
    out, t, cur = [], 0, None
    for tok in txt.split():
        if tok == "|":
            if t % bar:
                problems.append(f"{name} {v}: bar line at {t}")
            continue
        if tok in ("r*", "?*"):
            out.append((t, total - t, None if tok[0] == "r" else "?"))
            t = total
            break
        m = re.fullmatch(r"([+-]?)([1-7xr?])([,']*)([whqes]\.?)?", tok)
        if not m:
            raise SystemExit(f"{name} {v}: '{tok}'")
        if m[4]:
            cur = length(m[4])
        if m[2] in "r?":
            p = None if m[2] == "r" else "?"
        else:
            p = -1 if m[2] == "x" else SC[mode][int(m[2]) - 1]
            p += BASE[v] + (m[1] == "+") - (m[1] == "-") - 12 * m[3].count(",") + 12 * m[3].count("'")
        out.append((t, cur, p))
        t += cur
    if t != total:
        problems.append(f"{name} {v}: {t} sixteenths, not {total}")
    return out


def harmony(txt, mode, bar, name):
    out, t = [], 0
    for tok in txt.split():
        if tok == "|":
            if t % bar:
                problems.append(f"{name} H: bar line at {t}")
            continue
        c, d = tok.split(":")
        d = length(d)
        m = re.fullmatch(r"([iIvV]+)([64]?)", c)
        root, q = ROOT[mode][m[1]]
        inv = m[2] == "6"
        if m[2] == "4":
            q = "4"
        n = 2 if d == 16 else 1
        for k in range(n):
            out.append({"t": t, "d": d // n, "root": root, "q": q, "inv": inv, "name": c, "same": k > 0,
                        "pcs": [(root + x) % 12 for x in TY[q]]})
            t += d // n
    return out, t


def scale(sl, mode):
    s = set(SC[mode])
    for p in sl["pcs"]:
        if p in s:
            continue
        s.add(p)
        if mode == "min":
            s -= {11: {10}, 4: {3}, 9: {8}, 6: {5}, 1: {2}}.get(p, set())
            if p == 11:
                s -= {8}
                s |= {9}
        else:
            s -= {10: {11}, 6: {5}, 8: {7}, 1: {0}, 3: {4}}.get(p, set())
    if mode == "min" and sl["q"] == "4" and sl["root"] == 7:   # the fourth over V: V's own scale to come
        s = (s - {10, 8}) | {11, 9}
    return s


def at(notes, t):
    for n in notes:
        if n[0] <= t < n[0] + n[1]:
            return n[2]
    return None


def perfect(a, b):
    return (a - b) % 12 in (0, 7)


def parallel(a0, b0, a1, b1):
    """two voices going a0->a1, b0->b1: consecutive fifths, octaves or unisons"""
    if None in (a0, b0, a1, b1) or a0 == a1 or b0 == b1:
        return False
    return perfect(max(a0, b0), min(a0, b0)) and (abs(a0 - b0) % 12) == (abs(a1 - b1) % 12)


def solve(slots, V, mode, name):
    """the open voices at each harmony, by a beam search"""
    key = [set(scale(s, mode)) for s in slots]
    fixed = {}
    for v in VN:
        f = []
        for s in slots:
            ns = [n for n in V[v] if n[0] < s["t"] + s["d"] and n[0] + n[1] > s["t"]]
            f.append("?" if ns and ns[0][2] == "?" else [n[2] for n in ns])
        fixed[v] = f
    rng = {"A": (55, 71), "T": (47, 65), "B": (38, 57)}
    want = {"A": 62, "T": 56, "B": 46}
    beam = [(0.0, None, [])]
    for i, s in enumerate(slots):
        last = i == len(slots) - 1
        cand = {}
        for v in VN:
            f = fixed[v][i]
            if f != "?":
                cand[v] = [tuple(f)]
                continue
            pcs = s["pcs"]
            if v == "B":
                pcs = [s["pcs"][1 if s["inv"] else 0]]
                nx = slots[i + 1] if not last else None   # (the other position, where the tune asks for it)
                if 0 < i and nx and s["q"] in "Mm" and not name.startswith("r") and not (nx["root"] == s["root"]) and \
                        slots[i - 1]["root"] != s["root"] and not (nx["d"] >= 12 and i == len(slots) - 2):
                    pcs = [s["pcs"][0], s["pcs"][1]]
            cand[v] = [(p,) for p in range(rng[v][0], rng[v][1] + 1) if p % 12 in [(x + 7) % 12 for x in pcs]]
        nxt = []
        combos = []
        for S in cand["S"]:
            for A in cand["A"]:
                for T in cand["T"]:
                    for B in cand["B"]:
                        q = [S, A, T, B]
                        c, bad, snd = 0.0, False, [x for x in q if x[0] is not None]
                        for a in range(3):       # the voices in order, near each other
                            for b in range(a + 1, 4):
                                if q[a][0] is None or q[b][0] is None:
                                    continue
                                lo = min(x for x in q[a] if x is not None)
                                hi = max(x for x in q[b] if x is not None)
                                if hi > lo:
                                    bad = True
                                elif hi == lo:
                                    c += 11
                        if bad:
                            continue
                        up = [x[0] for x in q[:3] if x[0] is not None]
                        for a in range(len(up) - 1):
                            g = up[a] - up[a + 1]
                            c += 0 if g <= 12 else 8 * (g - 12)
                        if q[3][0] is not None and up:
                            g = up[-1] - q[3][0]
                            c += 2 * max(0, g - 19) + (5 if g < 7 and q[3][0] < 48 else 0) + (4 if g < 4 else 0)
                        pcs = [(x[0] - 7) % 12 for x in snd]
                        if len(snd) >= 3:
                            c += 0 if s["pcs"][1] in pcs else 25   # the third (or the fourth held)
                            c += 0 if s["pcs"][2] in pcs or s["pcs"][1] not in pcs else 2
                        elif len(snd) == 2:
                            c += 0 if s["pcs"][1] in pcs else 5
                        if snd and (snd[-1][0] - 7) % 12 == s["pcs"][2] and fixed["B"][i] != "?" and len(snd) > 1:
                            c += 14                                 # (no six-four)
                        for lead in ([11] if 11 in s["pcs"] else []) + ([6] if 6 in s["pcs"] and s["q"] == "M" else []):
                            c += 30 * max(0, pcs.count(lead) - 1)
                        if s["q"] == "4":
                            c += 40 * max(0, pcs.count(s["pcs"][1]) - 1)
                        elif len(snd) == 4:
                            c += 3 * max(0, pcs.count(s["pcs"][1]) - 1) * (1.5 if s["q"] == "M" else 0.5)
                        if fixed["B"][i] == "?" and (q[3][0] - 7) % 12 != s["pcs"][1 if s["inv"] else 0]:
                            c += 7
                        for v, x in zip(VN, q):
                            if fixed[v][i] == "?":
                                c += 0.18 * abs(x[0] - want[v])
                        combos.append((c, q))
        combos.sort(key=lambda x: x[0])
        combos = combos[:90]
        for (c0, prev, path) in beam:
            for (c, q) in combos:
                k = c0 + c
                if prev:
                    ps = slots[i - 1]
                    for a in range(4):
                        x0, x1 = prev[a][-1], q[a][0]
                        if x0 is None or x1 is None:
                            if s["q"] == "4" and x1 is not None and (x1 - 7) % 12 == s["pcs"][1]:
                                k += 60
                            continue
                        free = fixed[VN[a]][i] == "?" or fixed[VN[a]][i - 1] == "?"
                        m = abs(x1 - x0)
                        if free:
                            if a < 3:
                                k += (0.6 * m if m <= 2 else 1.2 + 0.8 * m if m <= 5 else 7 + 3 * (m - 5))
                                k += 1.6 if m == 0 and s["d"] >= 8 and not last else 0
                                k += 12 if m == 6 else 0
                            else:
                                k += (0 if m <= 7 else 4 if m == 12 else 3 + (m - 7)) + (6 if m in (6, 10, 11) else 0)
                                k += 3 if m == 0 and not s["same"] else 0
                        if s["q"] == "4" and (x1 - 7) % 12 == s["pcs"][1] and x0 != x1:
                            k += 60                                  # prepared
                        if ps["q"] == "4" and (x0 - 7) % 12 == ps["pcs"][1] and x0 - x1 not in (1, 2):
                            k += 60                                  # resolved
                        if (x0 - 7) % 12 == 11 and s["root"] == 0 and ps["root"] == 7 and x1 != x0 + 1:
                            k += 9 if a in (1, 2) else 25
                        for b in range(a + 1, 4):
                            y0, y1 = prev[b][-1], q[b][0]
                            if y0 is None or y1 is None:
                                continue
                            if parallel(x0, y0, x1, y1):
                                k += 200
                            if prev[a][0] is not None and prev[b][0] is not None and (len(prev[a]) > 1 or len(prev[b]) > 1) \
                                    and parallel(prev[a][0], prev[b][0], x1, y1):
                                k += 15
                            if a == 0 and b == 3 and x1 != x0 and y1 != y0 and perfect(x1, y1) and \
                                    (x1 > x0) == (y1 > y0) and abs(x1 - x0) > 2:
                                k += 5                               # (hidden, the top leaping)
                            if y1 > x0 or x1 < y0:
                                k += 3                               # (overlap)
                nxt.append((k, q, path + [q]))
        nxt.sort(key=lambda x: x[0])
        seen, beam = set(), []
        for x in nxt:
            sig = str(x[1])
            if sig in seen:
                continue
            seen.add(sig)
            beam.append(x)
            if len(beam) >= 60:
                break
    cost, _, path = beam[0]
    out = {}
    for vi, v in enumerate(VN):
        ns, done = [], set()
        for i, s in enumerate(slots):
            if fixed[v][i] == "?":
                ns.append([s["t"], s["d"], path[i][vi][0]])
            if v == "B" and path[i][3][0] is not None:
                s["inv"] = (path[i][3][0] - 7) % 12 == s["pcs"][1]
        for n in V[v]:
            if n[2] != "?":
                ns.append(list(n))
        ns.sort()
        out[v] = ns
    return cost, out


def slot_at(slots, t):
    for s in slots:
        if s["t"] <= t < s["t"] + s["d"]:
            return s
    return slots[-1]


def enliven(slots, V, free, mode, bar, name):
    """suspensions and passing notes in the voices the solver wrote; repeated notes held"""
    end = slots[-1]["t"]
    others = lambda v: [w for w in VN if w != v]
    lastsus = -99
    seed = sum(map(ord, name))
    for v in "AT":
        ns = V[v]
        i = 0
        while i < len(ns) - 1:
            a, b = ns[i], ns[i + 1]
            if a[2] is None or b[2] is None or not free(v, a[0]) or not free(v, b[0]):
                i += 1
                continue
            s = slot_at(slots, b[0])
            strong = b[0] % (8 if bar == 16 else 4) == 0
            dl = 4 if b[1] >= 8 and a[1] >= 4 else 2
            if a[2] - b[2] in (1, 2) and strong and b[1] >= 4 and a[1] >= dl and b[0] < end and abs(b[0] - lastsus) >= bar \
                    and (a[2] - 7) % 12 not in s["pcs"] and s["q"] != "4":
                ok = True
                for w in others(v):
                    q = at(V[w], b[0])
                    if q is None:
                        continue
                    if abs(q - a[2]) in (1, 13) or (w != "B" and (q - b[2]) % 12 == 0):
                        ok = False
                    if w == "B" and q - b[2] == 0:
                        ok = False
                    for n in V[w]:                 # no one moves against the resolution
                        if n[0] == b[0] + dl:
                            ok = False
                if ok:
                    lastsus = b[0]
                    a[1] += dl
                    b[0] += dl
                    b[1] -= dl
            i += 1
    for v in "BTA":
        ns = V[v]
        i = 0
        cnt = 0
        while i < len(ns) - 1:
            a, b = ns[i], ns[i + 1]
            i += 1
            if a[2] is None or b[2] is None or not free(v, a[0]) or a[1] < 4 or abs(a[2] - b[2]) not in (3, 4):
                continue
            d = 4 if a[1] >= 12 or (a[1] == 8 and v == "B") else 2
            t = b[0] - d
            sl = slot_at(slots, t)
            sc = scale(sl, mode)
            mids = [p for p in range(min(a[2], b[2]) + 1, max(a[2], b[2])) if (p - 7) % 12 in sc]
            if len(mids) != 1:
                continue
            p, ok = mids[0], True
            for w in others(v):
                q, q1 = at(V[w], t), at(V[w], b[0])
                qe = at(V[w], b[0] - 1)
                if q is None:
                    continue
                if (w < v and False) or abs(q - p) in (1, 13) or q == p or abs(qe - p) in (0, 1, 13):
                    ok = False
                if parallel(p, qe, b[2], q1):
                    ok = False
                if parallel(a[2], at(V[w], t - 1), p, q):
                    ok = False
                for n in V[w]:                     # with another voice moving: only thirds, sixths and the like
                    if n[0] == t and (abs(n[2] - p) % 12 if n[2] is not None else 3) not in (3, 4, 8, 9, 0, 7):
                        ok = False
                    if n[0] == t and n[2] is not None and abs(n[2] - p) % 12 == 5:
                        ok = False
                order = VN.index(w) < VN.index(v)
                if (order and p >= q) or (not order and p <= q):
                    ok = False
            cnt += 1
            if v != "B" and (cnt + seed) % 3 == 0:
                ok = False
            if ok:
                a[1] -= d
                ns.insert(i, [t, d, p])
                i += 1
    for v in "AT":                                  # held where they repeat, struck again at the strong beats
        ns = V[v]
        i = 0
        while i < len(ns) - 1:
            a, b = ns[i], ns[i + 1]
            if a[2] is not None and a[2] == b[2] and free(v, b[0]) and free(v, a[0]) and b[0] % bar and \
                    (b[0] % 8 or bar == 12) and a[1] + b[1] <= 12:
                a[1] += b[1]
                ns.pop(i + 1)
            else:
                i += 1
    ns = V["B"]
    i = 0
    while i < len(ns) - 1:
        a, b = ns[i], ns[i + 1]
        if a[2] is not None and a[2] == b[2] and free("B", b[0]) and slot_at(slots, b[0])["same"]:
            a[1] += b[1]
            ns.pop(i + 1)
        else:
            i += 1


NN = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]


def nm(p):
    return "-" if p is None else NN[p % 12] + str(p // 12 - 1)


def check(slots, V, mode, name, bar):
    out = []
    ts = sorted({n[0] for v in VN for n in V[v]})
    for k, t in enumerate(ts):
        q = {v: at(V[v], t) for v in VN}
        s = slot_at(slots, t)
        snd = [(v, q[v]) for v in VN if q[v] is not None]
        for a in range(len(snd) - 1):
            if snd[a][1] < snd[a + 1][1]:
                out.append(f"{t // bar + 1}.{t % bar}: {snd[a][0]} below {snd[a + 1][0]}")
        if k:
            p = {v: at(V[v], t - 1) for v in VN}
            for a in range(4):
                for b in range(a + 1, 4):
                    if parallel(p[VN[a]], p[VN[b]], q[VN[a]], q[VN[b]]):
                        out.append(f"{t // bar + 1}.{t % bar}: parallel {VN[a]}{VN[b]} {nm(p[VN[a]])}/{nm(p[VN[b]])} -> "
                                   f"{nm(q[VN[a]])}/{nm(q[VN[b]])}")
        for v in VN:                                # a note outside the chord: stepped to and from, or held over
            for j, n in enumerate(V[v]):
                if n[0] != t or n[2] is None or (n[2] - 7) % 12 in s["pcs"]:
                    continue
                pr = V[v][j - 1][2] if j else None
                nx = V[v][j + 1][2] if j + 1 < len(V[v]) else None
                if t == s["t"]:
                    out.append(f"{t // bar + 1}.{t % bar}: {v} {nm(n[2])} off {s['name']} on the beat")
                elif nx is None or abs(nx - n[2]) > 2 or (pr is not None and abs(pr - n[2]) > 2):
                    out.append(f"{t // bar + 1}.{t % bar}: {v} {nm(n[2])} leaps off {s['name']}")
        have = [(x[1] - 7) % 12 for x in snd]
        if t == s["t"] and len(snd) == 4 and s["pcs"][1] not in have:
            sus = any(at(V[v], t) == at(V[v], t - 1) for v in "AT") if t else False
            if not sus:
                out.append(f"{t // bar + 1}.{t % bar}: {s['name']} without its third")
    return out


def show(name, V, slots, bar, total):
    print(f"== {name}")
    for b in range(total // bar):
        row = []
        for v in VN:
            row.append(v + ": " + " ".join(f"{nm(n[2])}{'' if n[1] == 4 else '/' + str(n[1])}" for n in V[v]
                                           if b * bar <= n[0] < (b + 1) * bar))
        ch = " ".join(s["name"] for s in slots if b * bar <= s["t"] < (b + 1) * bar)
        print(f"  {b + 1}: [{ch}] " + " | ".join(row))


def main():
    args = sys.argv[1:]
    pr = args[args.index("--print") + 1:] if "--print" in args else None
    outp = args[args.index("--out") + 1] if "--out" in args else None
    done, nbad = [], 0
    for st in STRAINS:
        name, idiom, mode, sec, beats, s, h = st[:7]
        extra = st[7] if len(st) > 7 else {}
        bar = beats * 4
        slots, total = harmony(h, mode, bar, name)
        V = {"S": voice(s, "S", mode, bar, total, name)}
        for v in "ATB":
            V[v] = voice(extra.get(v, "?*"), v, mode, bar, total, name)
        if beats == 3 and total != 96 or total not in (96, 128, 144, 160):
            problems.append(f"{name}: {total / bar} bars")
        if problems:
            print("\n".join(problems))
            return 1
        src = {v: list(V[v]) for v in VN}
        free = lambda v, t, src=src: at(src[v], t) == "?"
        # (a free voice's rests at a point's opening stay)
        cost, R = solve(slots, V, mode, name)
        enliven(slots, R, free, mode, bar, name)
        bad = check(slots, R, mode, name, bar)
        nbad += len(bad)
        if pr is not None and (not pr or name in pr):
            show(name, R, slots, bar, total)
        for b in bad:
            print(f"{name}  {b}")
        done.append((name, idiom, mode, sec, beats, total, R, slots))
    print(f"{len(done)} strains, {nbad} problems")
    if outp:
        emit(outp, done)
    return nbad != 0


def emit(path, done):
    data, slotd, rows = [], [], []
    for name, idiom, mode, sec, beats, total, V, slots in done:
        off, soff = len(data), len(slotd)
        idx = []
        for v in VN:
            idx.append(len(data) - off)
            for t, d, p in V[v]:
                data.append((0 if p is None else p, d))
        for s in slots:
            m = 0
            for p in scale(s, mode):
                m |= 1 << p
            slotd.append((s["d"], s["root"], "Mmd4".index(s["q"]), (V["B"] and 1 if s["inv"] else 0), m))
        rows.append(f"    {{{off}, {soff}, {{{', '.join(map(str, idx))}, {len(data) - off}}}, {len(slots)}, {total // (beats * 4)}, "
                    f"{beats}, ID_{idiom.upper()}, {int(mode == 'min')}, '{sec}'}},  /* {name} */")
    lines = ["/* SPDX-License-Identifier: MPL-2.0", " * LUTE BOOK: ashtonwallen, 2026 */",
             "/* Made by tools/book.py from tools/book_src.py: do not edit. The strains, each in four voices (treble, alto,",
             " * tenor, bass) on the final G4: notes as pitch (0 a rest) and length in sixteenths; and their harmonies: length,",
             " * root above the final, type (major, minor, diminished, a fourth held), the third in the bass, the scale. */",
             f"#define NSTRAINS {len(done)}", "static const strain_t STRAIN[NSTRAINS] = {"] + rows + ["};",
             "static const uint8_t BNOTE[][2] = {"]
    for i in range(0, len(data), 14):
        lines.append("    " + " ".join(f"{{{p}, {d}}}," for p, d in data[i:i + 14]))
    lines += ["};", "static const slot_t BSLOT[] = {"]
    for i in range(0, len(slotd), 6):
        lines.append("    " + " ".join("{%d, %d, %d, %d, 0x%03X}," % x for x in slotd[i:i + 6]))
    lines += ["};", ""]
    g0 = [i for i, d in enumerate(done) if d[1] == "ground"]
    ids = {"r1": 0, "r2": 1, "r3x": 2, "r3y": 3, "r4": 4, "r5": 5}
    lines[-1:] = ["/* which bass each ground's strain is over */", f"#define GROUND0 {g0[0]}",
                  "static const uint8_t GROUND_ID[] = {%s};" % ", ".join(str(ids[done[i][0].split("_")[0]]) for i in g0), ""]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"{path}: {len(data)} notes, {len(slotd)} harmonies")


sys.exit(main())
