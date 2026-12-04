#!/usr/bin/env python3
"""Offline sample tool for the AICA: Yamaha 4-bit ADPCM encode and decode, sign negate, 90 degree Hilbert shift.

  python tools/sampletool.py encode  in.wav out.adpcm            mono 16-bit WAV to AICA ADPCM (low nibble first)
  python tools/sampletool.py decode  in.adpcm out.wav RATE      AICA ADPCM back to a 16-bit mono WAV
  python tools/sampletool.py negate  in.adpcm out.adpcm         XOR 0x88 on every byte: the negated signal
  python tools/sampletool.py hilbert in.wav OUT_PREFIX          writes OUT_PREFIX_S.wav, _HP.wav (+H(S)), _HN.wav (-H(S))
  python tools/sampletool.py prep    in.wav out.wav RATE START LEN [PEAK_DB]   any 16-bit WAV: mono mix, cut LEN s from START s, 100 ms fade-out, resample, peak PEAK_DB (default -18)
  python tools/sampletool.py cut     in.wav out.wav RATE START LEN   LIBRARY audio: trim, mono mix and resample only, NO gain, NO fade; prints every level change in dB
  python tools/sampletool.py gen tone  out.wav RATE FREQ CYCLES [PEAK_DB]        sine loop, whole cycles from phase 0 (default peak -20)
  python tools/sampletool.py gen knock out.wav RATE [PEAK_DB [SHAPE]]                  synthetic dry wood knock, damped modes, 2 ms attack, 0.3 s (default peak -18; SHAPE 1 = E, 2 = E2 longer body 210-720 Hz)
  python tools/sampletool.py gen door  out.wav RATE [PEAK_DB [SWELL]]           synthetic soft door: low latch thunk; SWELL 1 (default) adds a quiet low air swell, 0.6 s; SWELL 0 = thunk only, 0.3 s
  python tools/sampletool.py gen noise out.wav RATE LEN LO HI [PEAK_DB]          band-limited pink-ish noise, exactly periodic so it loops (default peak -20)
  python tools/sampletool.py pack    in.wav OUT_PREFIX [loop]     S, +H, -H, -S as WAV and raw PCM16, S/+H/-H also ADPCM (-H ADPCM = XOR 0x88 of +H); prints bytes, KB, peak, RMS
  python tools/sampletool.py selftest                           tone test, prints the numbers, no files written

Needs numpy only. The ADPCM is the Yamaha AICA scheme as the FFmpeg adpcm_aica decoder and MAME model it (start predictor 0, step 127,
step clipped to 127..24576). It is checked against that software model; hardware decode is OPEN.
A loop must hold a whole number of cycles for the Hilbert file to loop without a seam (the FFT shift is circular).
"""
import sys, wave
import numpy as np

DIFF = (1, 3, 5, 7, 9, 11, 13, 15, -1, -3, -5, -7, -9, -11, -13, -15)
SCALE = (230, 230, 230, 230, 307, 409, 512, 614, 230, 230, 230, 230, 307, 409, 512, 614)
STEP_MIN, STEP_MAX = 127, 24576

def _tdiv(a, b):
    """C integer division, truncating toward zero (the decoder relies on it for exact sign symmetry)."""
    q = abs(a) // b
    return q if a >= 0 else -q

class _State:
    def __init__(self):
        self.pred, self.step = 0, STEP_MIN

    def expand(self, nib):
        self.pred = max(-32768, min(32767, self.pred + _tdiv(self.step * DIFF[nib], 8)))
        self.step = max(STEP_MIN, min(STEP_MAX, (self.step * SCALE[nib]) >> 8))
        return self.pred

# Hand-written: no library equivalent (stdlib audioop is IMA ADPCM with other tables, and gone in Python 3.13).
def adpcm_encode(pcm):
    """int16 array to bytes. Odd length gets one extra zero-delta nibble. Sample 2k is the low nibble of byte k."""
    st, nibs = _State(), []
    for s in pcm.tolist():
        d = int(s) - st.pred
        nib = min(7, abs(d) * 4 // st.step) + (8 if d < 0 else 0)
        nibs.append(nib)
        st.expand(nib)
    if len(nibs) & 1:
        nibs.append(0)
    return bytes(nibs[i] | (nibs[i + 1] << 4) for i in range(0, len(nibs), 2))

# Hand-written: no library equivalent (same reason as adpcm_encode).
def adpcm_decode(data):
    st, out = _State(), []
    for b in data:
        out.append(st.expand(b & 15))
        out.append(st.expand(b >> 4))
    return np.array(out, dtype=np.int16)

def adpcm_negate(data):
    return bytes(b ^ 0x88 for b in data)

def hilbert(x):
    """Circular 90 degree shift by FFT: +90 on positive frequencies, DC and Nyquist zeroed. Same RMS as x without DC."""
    n = len(x)
    f = np.fft.rfft(np.asarray(x, dtype=np.float64))
    h = -1j * np.sign(np.arange(len(f)))   # H(w) = -j sign(w); sin -> -cos with this sign, cos -> sin
    h[0] = 0
    if n % 2 == 0:
        h[-1] = 0
    return np.fft.irfft(f * h, n)

def to_int16(x):
    return np.clip(np.rint(x), -32768, 32767).astype(np.int16)

def read_wav(path):
    with wave.open(path, "rb") as w:
        if w.getnchannels() != 1 or w.getsampwidth() != 2:
            sys.exit("%s: need mono 16-bit PCM" % path)
        return np.frombuffer(w.readframes(w.getnframes()), dtype="<i2"), w.getframerate()

def write_wav(path, pcm, rate):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(np.asarray(pcm, dtype="<i2").tobytes())

def read_wav_mix(path):
    """Any channel count, 16-bit or 24-bit PCM: float mono mix on the 16-bit scale (+-32768) and the rate."""
    with wave.open(path, "rb") as w:
        sw, ch, raw = w.getsampwidth(), w.getnchannels(), w.readframes(w.getnframes())
        if sw == 2:
            x = np.frombuffer(raw, dtype="<i2").reshape(-1, ch).astype(np.float64)
        elif sw == 3:
            b = np.frombuffer(raw[:len(raw) // 3 * 3], dtype=np.uint8).reshape(-1, 3).astype(np.int32)
            v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
            x = (np.where(v >= 1 << 23, v - (1 << 24), v) / 256.0).reshape(-1, ch)
        else:
            sys.exit("%s: need 16-bit or 24-bit PCM" % path)
        return x.mean(axis=1), w.getframerate()

def resample(x, r_in, r_out):
    """FFT resample (zero or truncate the spectrum). numpy only: scipy.signal.resample_poly is not installed. Needs a faded-out end."""
    n_out = int(round(len(x) * r_out / r_in))
    f = np.fft.rfft(x)
    g = np.zeros(n_out // 2 + 1, dtype=complex)
    k = min(len(f), len(g))
    g[:k] = f[:k]
    return np.fft.irfft(g, n_out) * (n_out / len(x))

def level(pcm):
    """(peak dBFS, RMS dBFS) of an int16 array."""
    x = np.asarray(pcm, dtype=np.float64) / 32768
    return 20 * np.log10(max(np.abs(x).max(), 1e-9)), 20 * np.log10(max(np.sqrt(np.mean(x ** 2)), 1e-9))

def scale_to_peak(x, peak_db):
    return x * (10 ** (peak_db / 20) * 32768 / np.abs(x).max())

def prep(src, dst, rate, start, length, peak_db=-18.0):
    x, r = read_wav_mix(src)
    a = int(round(start * r))
    x = x[a:a + int(round(length * r))].copy()
    n = int(0.1 * r)                                  # 100 ms fade-out; the attack is untouched
    x[-n:] *= np.hanning(2 * n)[n:]
    x = to_int16(scale_to_peak(resample(x, r, rate), peak_db))
    write_wav(dst, x, rate)
    print("%s: %d samples, %d Hz, %.3f s, first sample %d, peak %.1f dBFS, RMS %.1f dBFS" % ((dst, len(x), rate, len(x) / rate, x[0]) + level(x)))

def cut(src, dst, rate, start, length):
    """Library audio keeps its sample values: trim, mono-fold and (only if the rate differs) resample. No gain, no normalise, no fade."""
    with wave.open(src, "rb") as w:
        raw = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, w.getnchannels())
    x, r = read_wav_mix(src)
    a = int(round(start * r))
    n = int(round(length * r))
    seg_ch = raw[a:a + n]
    seg = x[a:a + n]
    y = seg if rate == r else resample(seg, r, rate)
    out = to_int16(y)
    pk0, rms0 = level(raw)
    pk1, rms1 = level(seg_ch)
    pk2, rms2 = level(out)
    print("source file (all channels, whole file): peak %.2f dBFS, RMS %.2f dBFS, %d ch, %d Hz" % (pk0, rms0, raw.shape[1], r))
    print("source segment %.3f s from %.3f s, channels as stored: peak %.2f dBFS, RMS %.2f dBFS" % (length, start, pk1, rms1))
    print("output %s: %d smp, %d Hz mono, peak %.2f dBFS, RMS %.2f dBFS, first sample %d, last sample %d" % (dst, len(out), rate, pk2, rms2, out[0], out[-1]))
    print("level change segment -> output: peak %+.2f dB, RMS %+.2f dB (mono fold of %s%s)" % (pk2 - pk1, rms2 - rms1, "identical channels" if raw.shape[1] == 1 or np.array_equal(raw[:, 0], raw[:, -1]) else "DIFFERENT channels", ", resampled" if rate != r else ""))
    write_wav(dst, out, rate)

def gen_tone(dst, rate, freq, cycles, peak_db=-20.0):
    n = int(round(cycles * rate / freq))
    x = to_int16(scale_to_peak(np.sin(2 * np.pi * freq * np.arange(n) / rate), peak_db))
    write_wav(dst, x, rate)
    print("%s: %d samples, %.1f cycles, loop %s, peak %.1f dBFS, RMS %.1f dBFS" % ((dst, n, n * freq / rate, "seamless" if abs(n * freq / rate - round(n * freq / rate)) < 1e-9 else "NOT a whole number of cycles") + level(x)))

# Hand-written: no library equivalent (a fixed modal wood knock, ours, no licence question).
KNOCK_MODES = ((310.0, 1.0, 0.060), (480.0, 0.8, 0.050), (640.0, 0.6, 0.040), (790.0, 0.4, 0.030))   # Hz, amplitude, T60 in s

# Shape 2 follows the measured profile of the knock pass/fail list: body 150-600 Hz, -60 dB inside 150 ms, mono, nothing above 1 kHz.
KNOCK_MODES2 = ((210.0, 0.6, 0.120), (330.0, 1.0, 0.100), (470.0, 0.8, 0.080), (720.0, 0.5, 0.060))

def gen_knock(dst, rate, peak_db=-18.0, shape=1, length=0.3):
    n = int(round(length * rate))
    t = np.arange(n) / rate
    x = sum(a * np.exp(-6.908 * t / t60) * np.sin(2 * np.pi * f * t) for f, a, t60 in (KNOCK_MODES2 if shape == 2 else KNOCK_MODES))
    na = int(round(0.002 * rate))
    x[:na] *= np.hanning(2 * na)[:na]                  # 2 ms raised-cosine attack, starts at zero
    nf = int(0.1 * rate)
    x[-nf:] *= np.hanning(2 * nf)[nf:]                 # 100 ms fade-out (the modes are already at -200 dB by then)
    x = to_int16(scale_to_peak(x, peak_db))
    write_wav(dst, x, rate)
    print("%s: %d samples, %d Hz, %.3f s, first sample %d, peak %.1f dBFS, RMS %.1f dBFS" % ((dst, n, rate, n / rate, x[0]) + level(x)))

# Hand-written: no library equivalent. Soft door: a low latch thunk (two damped modes), then a quiet low swing of air (noise under 600 Hz, smooth swell, -20 dB).
def gen_door(dst, rate, peak_db=-18.0, swell=1):
    n = int(round((0.6 if swell else 0.3) * rate))
    t = np.arange(n) / rate
    thunk = sum(a * np.exp(-6.908 * t / t60) * np.sin(2 * np.pi * f * t) for f, a, t60 in ((140.0, 1.0, 0.070), (230.0, 0.7, 0.050)))
    na = int(round(0.004 * rate))
    thunk[:na] *= np.hanning(2 * na)[:na]
    fr = np.fft.rfftfreq(n, 1 / rate)
    air = np.fft.irfft(np.where((fr > 60) & (fr < 600), 1.0, 0.0) * np.exp(2j * np.pi * np.random.default_rng(2).random(len(fr))), n)
    air *= 0.1 * np.abs(thunk).max() / np.abs(air).max() * np.sin(np.pi * np.clip((t - 0.04) / 0.5, 0, 1)) ** 2
    x = thunk + air if swell else thunk
    nf = int(0.1 * rate)
    x[-nf:] *= np.hanning(2 * nf)[nf:]
    x = to_int16(scale_to_peak(x, peak_db))
    write_wav(dst, x, rate)
    print("%s: %d samples, %d Hz, %.3f s, first sample %d, peak %.1f dBFS, RMS %.1f dBFS" % ((dst, n, rate, n / rate, x[0]) + level(x)))

def gen_noise(dst, rate, length, lo, hi, peak_db=-20.0):
    """Random phase on every FFT bin in lo..hi Hz, amplitude ~ 1/sqrt(f) (pink-ish). The signal is periodic in its length, so it loops without a seam."""
    n = int(round(length * rate))
    fr = np.fft.rfftfreq(n, 1 / rate)
    mag = np.where((fr >= lo) & (fr <= hi), 1 / np.sqrt(np.maximum(fr, 1.0)), 0.0)
    ph = np.exp(2j * np.pi * np.random.default_rng(1).random(len(fr)))
    x = to_int16(scale_to_peak(np.fft.irfft(mag * ph, n), peak_db))
    write_wav(dst, x, rate)
    print("%s: %d samples, band %d-%d Hz, loops seamless, peak %.1f dBFS, RMS %.1f dBFS" % ((dst, n, lo, hi) + level(x)))

def pack(src, prefix, loop=False):
    """S, +H, -H. A one-shot is zero-padded to twice its length for the Hilbert shift, then cropped (no circular wrap)."""
    s, rate = read_wav(src)
    if loop:
        h = hilbert(s)
    else:
        h = hilbert(np.concatenate([s, np.zeros(len(s), dtype=s.dtype)]))[:len(s)]
    hp = to_int16(h)
    enc = {"S": adpcm_encode(s), "HP": adpcm_encode(hp)}
    enc["HN"] = adpcm_negate(enc["HP"])
    total16 = total4 = 0
    neg = lambda a: np.clip(-a.astype(np.int32), -32768, 32767).astype(np.int16)   # PCM16 negate: plain integer -x, +32767 at the rail
    for tag, pcm in (("S", s), ("HP", hp), ("HN", to_int16(-h)), ("SN", neg(s))):
        write_wav("%s_%s.wav" % (prefix, tag), pcm, rate)
        open("%s_%s.pcm16" % (prefix, tag), "wb").write(np.asarray(pcm, dtype="<i2").tobytes())   # headerless little-endian, as AICA reads it
        if tag != "SN":
            open("%s_%s.adpcm" % (prefix, tag), "wb").write(enc[tag])
            total16 += len(pcm) * 2; total4 += len(enc[tag])
        print("%-3s %6d samples  16-bit %6d B  ADPCM %5s B  peak %.1f dBFS  RMS %.1f dBFS" % ((tag, len(pcm), len(pcm) * 2, len(enc[tag]) if tag != "SN" else "-") + level(pcm)))
    print("S, +H, -H: 16-bit %.1f KB, ADPCM %.1f KB (1 KB = 1024 B)" % (total16 / 1024, total4 / 1024))

def snr_db(ref, test):
    ref, test = ref.astype(np.float64), test.astype(np.float64)
    return 10 * np.log10(np.sum(ref ** 2) / max(np.sum((ref - test) ** 2), 1e-12))

def selftest():
    rate, f0, n = 22050, 441.0, 2250                      # 50 samples per cycle, 45 whole cycles
    t = np.arange(n)
    s = to_int16(16000 * np.sin(2 * np.pi * f0 * t / rate))
    enc = adpcm_encode(s)
    dec = adpcm_decode(enc)[:n]
    print("tone: %d samples, %d Hz, %d bytes 16-bit, %d bytes ADPCM" % (n, rate, n * 2, len(enc)))
    print("ADPCM round trip SNR: %.1f dB; after the first 64 samples (step ramp-up) %.1f dB, max error %d LSB" % (snr_db(s, dec), snr_db(s[64:], dec[64:]), int(np.max(np.abs(s[64:].astype(int) - dec[64:])))))
    neg = adpcm_decode(adpcm_negate(enc))[:n]
    exact = bool(np.all(neg.astype(int) == -dec.astype(int)))
    print("XOR 0x88 == exact negate of the decoded signal (tone): %s" % ("VERIFIED" if exact else "NOT VERIFIED"))
    # Edge cases. Negate by XOR is exact while the predictor never touches the int16 rails: the rails are asymmetric (+32767, -32768).
    rng = np.random.default_rng(1)
    cases = {"noise full scale": to_int16(rng.uniform(-32768, 32767, 20000)),
             "noise 70% scale": to_int16(rng.uniform(-23000, 23000, 20000)),
             "rail": np.array([32767] * 200 + [-32768] * 200, dtype=np.int16),
             "silence": np.zeros(500, dtype=np.int16)}
    for name, c in cases.items():
        d = adpcm_decode(adpcm_encode(c)).astype(int)
        nn = adpcm_decode(adpcm_negate(adpcm_encode(c))).astype(int)
        err = np.abs(nn + d)
        print("  %-17s negate mismatches %5d of %5d samples, worst %d LSB, decoded peak %d" % (name, int(np.sum(err != 0)), len(c), int(err.max()), int(np.abs(d).max())))
    hp = hilbert(s)
    hh = hilbert(hp)
    print("Hilbert: RMS S %.1f, H %.1f; H(H(S)) + S max %.3f LSB (want ~0)" % (np.sqrt(np.mean(s.astype(float) ** 2)), np.sqrt(np.mean(hp ** 2)), np.max(np.abs(hh + s))))
    c = np.cos(2 * np.pi * f0 * t / rate)
    sn = np.sin(2 * np.pi * f0 * t / rate)
    # S = A sin(wt); +H(S) should be -A cos(wt), so the phase of H relative to S is +90 degrees (a cosine lead is -cos here).
    a_c, a_s = 2 * np.mean(hp * c), 2 * np.mean(hp * sn)
    print("H(S) = %.1f cos + %.1f sin (S is 16000 sin): quadrature, cross term %.2f" % (a_c, a_s, a_s))
    hp16, hn16 = to_int16(hp), to_int16(-hp)
    print("+H and -H as int16 sum to max |%d| (want 0, or 1 only at -32768)" % int(np.max(np.abs(hp16.astype(int) + hn16.astype(int)))))
    eh = adpcm_encode(hp16)
    dh = adpcm_decode(eh)[:n]
    print("ADPCM +H SNR %.1f dB (after 64 samples %.1f dB)" % (snr_db(hp16, dh), snr_db(hp16[64:], dh[64:])))
    differ = sum(1 for a, b in zip(adpcm_encode(hn16), adpcm_negate(eh)) if a != b)
    print("-H: encode(-H) vs XOR 0x88 of encode(+H): %d of %d bytes differ (a zero-delta tie picks nibble 0 but XOR gives 8, and the paths differ from there); decoded XOR copy == -decoded +H: %s" %
          (differ, len(eh), "yes" if np.all(adpcm_decode(adpcm_negate(eh))[:n].astype(int) == -dh.astype(int)) else "NO"))

def main(argv):
    if len(argv) >= 2 and argv[1] == "selftest":
        return selftest()
    if len(argv) == 4 and argv[1] == "encode":
        pcm, _ = read_wav(argv[2]); open(argv[3], "wb").write(adpcm_encode(pcm))
    elif len(argv) == 5 and argv[1] == "decode":
        write_wav(argv[3], adpcm_decode(open(argv[2], "rb").read()), int(argv[4]))
    elif len(argv) == 4 and argv[1] == "negate":
        open(argv[3], "wb").write(adpcm_negate(open(argv[2], "rb").read()))
    elif len(argv) in (7, 8) and argv[1] == "prep":
        prep(argv[2], argv[3], int(argv[4]), float(argv[5]), float(argv[6]), *map(float, argv[7:]))
    elif len(argv) == 7 and argv[1] == "cut":
        cut(argv[2], argv[3], int(argv[4]), float(argv[5]), float(argv[6]))
    elif len(argv) in (7, 8) and argv[1:3] == ["gen", "tone"]:
        gen_tone(argv[3], int(argv[4]), float(argv[5]), float(argv[6]), *map(float, argv[7:]))
    elif len(argv) in (5, 6, 7) and argv[1:3] == ["gen", "knock"]:
        gen_knock(argv[3], int(argv[4]), *(float(a) for a in argv[5:6]), *(int(a) for a in argv[6:7]))
    elif len(argv) in (5, 6, 7) and argv[1:3] == ["gen", "door"]:
        gen_door(argv[3], int(argv[4]), *(float(a) for a in argv[5:6]), *(int(a) for a in argv[6:7]))
    elif len(argv) in (8, 9) and argv[1:3] == ["gen", "noise"]:
        gen_noise(argv[3], int(argv[4]), float(argv[5]), float(argv[6]), float(argv[7]), *map(float, argv[8:]))
    elif len(argv) in (4, 5) and argv[1] == "pack":
        pack(argv[2], argv[3], len(argv) == 5 and argv[4] == "loop")
    elif len(argv) == 4 and argv[1] == "hilbert":
        pcm, rate = read_wav(argv[2]); h = hilbert(pcm)
        write_wav(argv[3] + "_S.wav", pcm, rate); write_wav(argv[3] + "_HP.wav", to_int16(h), rate); write_wav(argv[3] + "_HN.wav", to_int16(-h), rate)
    else:
        sys.exit(__doc__)

if __name__ == "__main__":
    main(sys.argv)
