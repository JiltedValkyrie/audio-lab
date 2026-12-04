"""Read a capture of the spike mode run and print what the chip did: TL step (AICA-052), DIPAN step (AICA-050), cutoff corners (AICA-062), reverb time per preset against the model.

One capture, started before the spike run begins and stopped after it ends, no editing: the three marker knocks that open the run and the three that close it
(tools/knockgen.py build_spike) are found on their own, and every other time comes from the same schedule. Only numbers are printed; no audio is written anywhere.

Usage:  python tools/spike_analyze.py capture.wav
        python tools/spike_analyze.py --selftest      (a synthetic capture made on the host: checks this script, says nothing about the chip)
Capture: WAV, PCM 16 or 24 bit, 44.1 or 48 kHz, stereo, straight from the hardware output, no processing, no normalising, the hardware volume unchanged during the run.
"""
import math, os, sys, wave
import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import knockgen as k


def read_wav(path):
    with wave.open(path, "rb") as w:
        n, ch, sw, fs = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768.0
    elif sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        v = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
        v = np.where(v & 0x800000, v - 0x1000000, v)
        x = v.astype(np.float64) / 8388608.0
    else:
        raise SystemExit("WAV must be PCM 16 or 24 bit")
    return x.reshape(-1, ch)[:, :2] if ch >= 2 else np.repeat(x.reshape(-1, 1), 2, axis=1), fs


def envelope(x, fs, ms=5):
    n = int(fs * ms / 1000)
    m = np.max(np.abs(x), axis=1)
    m = m[: len(m) // n * n].reshape(-1, n).max(axis=1)
    return m, n / fs


def onsets(x, fs):
    env, dt = envelope(x, fs)
    thr = max(env.max() * 0.05, 1e-4)
    out, i, quiet = [], 0, int(0.2 / dt)
    while i < len(env):
        if env[i] > thr and (not out or i - out[-1][1] > quiet):
            out.append([i * dt, i])
            j = i
            while j < len(env) and env[j] > thr:
                j += 1
            out[-1][1] = j
            i = j
        else:
            i += 1
    return [o[0] for o in out]


def find_triplet(ons, first=True):
    cands = [i for i in range(len(ons) - 2) if abs(ons[i + 1] - ons[i] - 0.5) < 0.06 and abs(ons[i + 2] - ons[i + 1] - 0.5) < 0.06]
    if not cands:
        raise SystemExit("marker knocks not found: is the capture the whole run?")
    return ons[cands[0] if first else cands[-1]]


def band_db(x, fs, t0, ms):
    a, b = int(t0 * fs), int((t0 + ms / 1000.0) * fs)
    seg = x[a:b]
    return 10 * math.log10(float(np.mean(seg ** 2)) * 2 + 1e-18)


def spec(x, fs, t0, ms=300):
    a, b = int(t0 * fs), int((t0 + ms / 1000.0) * fs)
    seg = (x[a:b, 0] + x[a:b, 1]) * np.hanning(b - a)
    return np.abs(np.fft.rfft(seg, 1 << 15)) ** 2, np.fft.rfftfreq(1 << 15, 1.0 / fs)


def rt60(x, fs, t0, t1):
    a, b = int((t0 + 0.12) * fs), int(t1 * fs)
    e = np.sum(x[a:b] ** 2, axis=1)
    sch = np.cumsum(e[::-1])[::-1]
    db = 10 * np.log10(sch / sch[0] + 1e-18)
    t = np.arange(len(db)) / fs
    m = (db < -5) & (db > -25)
    if m.sum() < 20:
        return None
    sl = np.polyfit(t[m], db[m], 1)[0]
    return -60.0 / sl if sl < 0 else None


def analyse(x, fs):
    k.build_script()
    k.build_spike()
    ons = onsets(x, fs)
    t_open = find_triplet(ons, True) - k.SPIKE_MARK_MS[0] / 1000.0
    t_close = find_triplet(ons, False)
    end_ms = [e for e in k.SPIKE_INFO if e[1] == "mark"][3][0]
    drift = (t_close - t_open) * 1000.0 / end_ms
    print("markers: run t = 0 at %.3f s in the capture, closing markers at %.3f s, clock ratio %.5f (1.00000 = the capture clock agrees with the hardware)" % (t_open, t_close, drift))
    T = lambda t_ms: t_open + t_ms * drift / 1000.0
    print("capture noise floor: %.1f dBFS" % band_db(x, fs, max(0.0, t_open - 1.5), 1000))

    print("\nTL steps (AICA-052). energy of each knock relative to TL 0x00, mean of the two TL 0x00 knocks:")
    tl = [e for e in k.SPIKE_INFO if e[1] == "tl"]
    lv = {}
    for t, _, code in tl:
        lv.setdefault(code, []).append(band_db(x, fs, T(t), 250))
    ref = float(np.mean(lv[0]))
    print("  drift between the two TL 0x00 knocks: %.2f dB" % (lv[0][0] - lv[0][1]))
    per16 = []
    for code in sorted(lv):
        d = float(np.mean(lv[code])) - ref
        print("  TL 0x%02X: %+6.2f dB" % (code, d))
        if code:
            per16.append(-d * 16.0 / code)
    if per16:
        m = float(np.median(per16))
        print("  per 0x10: %.2f dB -> %s" % (m, "6 dB per 0x10 (0.375 dB a unit)" if abs(m - 6) < 1.2 else "3 dB per 0x10 (0.1875 dB a unit)" if abs(m - 3) < 0.8 else "neither: read the table"))

    print("\nDIPAN steps (AICA-050). right minus left energy of each knock, DISDL 15; codes 0x01-0x0F turn the left side down, 0x11-0x1F the right:")
    pan = [e for e in k.SPIKE_INFO if e[1] == "pan"]
    per_step = []
    for t, _, code in pan:
        a, b = int(T(t) * fs), int((T(t) + 0.25) * fs)
        el = float(np.mean(x[a:b, 0] ** 2)) + 1e-18
        er = float(np.mean(x[a:b, 1] ** 2)) + 1e-18
        d = 10 * math.log10(er / el)
        steps = code & 0x0F
        print("  DIPAN 0x%02X: R - L %+6.2f dB" % (code, d))
        if 0 < steps < 15:
            per_step.append(abs(d) / steps)
    if per_step:
        m = float(np.median(per_step))
        print("  per step: %.2f dB -> %s" % (m, "3 dB a step (as the docs say)" if abs(m - 3) < 0.6 else "not 3 dB a step: read the table"))

    print("\ncutoff codes (AICA-062). -3 dB corner of each knock against the open-filter knock, Q 4 (0 dB):")
    hz = [e for e in k.SPIKE_INFO if e[1] == "hz"]
    open_t = [t for t, _, h in hz if h == 0][0]
    so, f = spec(x, fs, T(open_t))
    for t, _, h in hz:
        if not h:
            continue
        s, _ = spec(x, fs, T(t))
        r = 10 * np.log10((s + 1e-18) / (so + 1e-18))
        w = np.ones(41) / 41
        rs = np.convolve(r, w, mode="same")
        lo = np.searchsorted(f, 80)
        idx = np.where((rs[lo:] < -3) & (f[lo:] > 100))[0]
        corner = f[lo + idx[0]] if len(idx) else None
        print("  asked %5d Hz, code 0x%04X: measured -3 dB corner %s" % (h, k.flv(h), "%.0f Hz" % corner if corner else "not found (above the knock's own band?)"))

    print("\nreverb time per preset (model vs capture, Schroeder, T20 x 3). the knock itself is skipped for 120 ms:")
    rooms = [e for e in k.SPIKE_INFO if e[1] == "room"]
    for i, (t, _, p) in enumerate(rooms):
        nxt = rooms[i + 1][0] - 400 if i + 1 < len(rooms) else t + 2000
        r = rt60(x, fs, T(t), T(nxt))
        print("  %-8s model design RT %.2f s, capture RT %s" % (k.PRESETS[p]["name"], k.PRESETS[p]["rt"], "%.2f s" % r if r else "not measurable (too short or too noisy)"))


def selftest():
    fs = 48000
    rng = np.random.RandomState(1)
    knock = rng.randn(int(0.15 * fs)) * np.exp(-np.arange(int(0.15 * fs)) / (0.03 * fs)) * 0.3
    k.build_script()
    k.build_spike()
    total = int((k.SPIKE_INFO[-1][0] / 1000.0 + 6.0) * fs)
    out = np.zeros((total + int(2 * fs), 2))
    base = 1.0
    for t, kind, v in k.SPIKE_INFO:
        sig = knock.copy()
        gl = gr = 1.0
        if kind == "tl":
            sig *= 10 ** (-6.0 * v / 16 / 20)
        if kind == "pan" and v & 0x0F:
            g = 0.0 if (v & 0x0F) == 15 else 10 ** (-3.0 * (v & 0x0F) / 20)
            gl, gr = (g, 1.0) if v < 0x10 else (1.0, g)
        if kind == "hz" and v:
            a = 1 - math.exp(-2 * math.pi * v / fs)
            st = 0.0
            for i in range(len(sig)):
                st += a * (sig[i] - st)
                sig[i] = st
        if kind == "room":
            rt = k.PRESETS[v]["rt"]
            n = int(min(2.0, rt * 1.5 + 0.3) * fs)
            tail = rng.randn(n) * np.exp(-np.arange(n) * 6.9 / (rt * fs)) * 0.1
            sig = np.concatenate([sig, tail])
        a = int((base + t / 1000.0) * fs)
        out[a:a + len(sig), 0] += sig * gl
        out[a:a + len(sig), 1] += sig * gr
    out += rng.randn(*out.shape) * 1e-5
    analyse(out, fs)


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        selftest()
    elif len(sys.argv) == 2:
        x, fs = read_wav(sys.argv[1])
        analyse(x, fs)
    else:
        print(__doc__)
