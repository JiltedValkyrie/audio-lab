#!/usr/bin/env python3
"""Offline sample tool for the AICA: Yamaha 4-bit ADPCM encode and decode, sign negate, 90 degree Hilbert shift.

  python tools/sampletool.py encode  in.wav out.adpcm            mono 16-bit WAV to AICA ADPCM (low nibble first)
  python tools/sampletool.py decode  in.adpcm out.wav RATE      AICA ADPCM back to a 16-bit mono WAV
  python tools/sampletool.py negate  in.adpcm out.adpcm         XOR 0x88 on every byte: the negated signal
  python tools/sampletool.py hilbert in.wav OUT_PREFIX          writes OUT_PREFIX_S.wav, _HP.wav (+H(S)), _HN.wav (-H(S))
  python tools/sampletool.py selftest                           tone test, prints the numbers, no files written

Needs numpy only. The ADPCM is the Yamaha AICA scheme as the FFmpeg adpcm_aica decoder and MAME model it (start predictor 0, step 127,
step clipped to 127..24576). It is checked against that software model. NOT checked against the console: no console run yet.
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
    elif len(argv) == 4 and argv[1] == "hilbert":
        pcm, rate = read_wav(argv[2]); h = hilbert(pcm)
        write_wav(argv[3] + "_S.wav", pcm, rate); write_wav(argv[3] + "_HP.wav", to_int16(h), rate); write_wav(argv[3] + "_HN.wav", to_int16(-h), rate)
    else:
        sys.exit(__doc__)

if __name__ == "__main__":
    main(sys.argv)
