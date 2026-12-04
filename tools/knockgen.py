#!/usr/bin/env python3
"""Host tool for the Knock demo (closes the "DSP assembler / simulator" gap). Writes src/demo/knock/knock_data.c and src/core/al_dsp_data.c.

1. Assembles the AICA DSP program (mono reverb tail + sign-only Pro Logic style encode) into MPRO words, COEF and MADRS data per room preset.
2. Runs that program in a small model of the DSP step loop (reading aid: flycast core/hw/aica/dsp_interp.cpp, MPRO field layout from dsp.cpp DecodeInst,
   Corlett notes). The model is NOT the chip: every number printed here is a host ESTIMATE until a capture says otherwise.
3. Builds the 90 s script: per knock the register values (DISDL, DIPAN, TL, send bus and level, filter word, pitch), so the SH-4 does no maths at run time.
   All pan, dB and log curves are computed here (SH4ZAM has no table builder; no hand maths on the target).
Usage: python tools/knockgen.py [--check]   (--check prints the host numbers and writes nothing)
"""
import math, random, sys, os

FS = 44100.0
FADE_N = 44        # raised-cosine edge baked into each sample at load: 44 samples = 2 ms at 22050 Hz (must equal AL_FADE_N in src/core/al_dsp_data.h)

# ---------------------------------------------------------------- assembler
def ins(TRA=0, TWT=0, TWA=0, XSEL=0, YSEL=0, IRA=0, IWT=0, IWA=0, TABLE=0, MWT=0, MRD=0, EWT=0, EWA=0,
        ADRL=0, FRCL=0, SHFT=0, YRL=0, NEGB=0, ZERO=0, BSEL=0, NOFL=0, MASA=0, ADREB=0, NXADR=0):
    w0 = (TRA << 9) | (TWT << 8) | (TWA << 1)
    w1 = (XSEL << 15) | (YSEL << 13) | (IRA << 7) | (IWT << 6) | (IWA << 1)
    w2 = (TABLE << 15) | (MWT << 14) | (MRD << 13) | (EWT << 12) | (EWA << 8) | (ADRL << 7) | (FRCL << 6) | (SHFT << 4) | (YRL << 3) | (NEGB << 2) | (ZERO << 1) | BSEL
    w3 = (NOFL << 15) | (MASA << 9) | (ADREB << 8) | (NXADR << 7)
    return (w0 << 48) | (w1 << 32) | (w2 << 16) | w3

def K(x):
    """coefficient as 13 bit signed (4096 = 1.0, range -4096 .. 4095)"""
    return max(-4096, min(4095, int(round(x * 4096)))) & 0x1FFF

# ---------------------------------------------------------------- model of the step loop (flycast dsp_interp.cpp as reading aid)
def pack(val):
    sign = (val >> 23) & 1
    temp = (val ^ (val << 1)) & 0xFFFFFF
    exponent = 0
    for _ in range(12):
        if temp & 0x800000:
            break
        temp = (temp << 1) & 0xFFFFFF
        exponent += 1
    val = val << (exponent if exponent < 12 else 11)
    val = (val >> 11) & 0x7FF
    return (val | (sign << 15) | (exponent << 11)) & 0xFFFF

def unpack(v):
    sign = (v >> 15) & 1
    exponent = (v >> 11) & 0xF
    uval = (v & 0x7FF) << 11
    uval |= sign << 22
    if exponent > 11:
        exponent = 11
    else:
        uval ^= 1 << 22
    uval |= sign << 23
    uval &= 0xFFFFFF
    if uval & 0x800000:
        uval -= 1 << 24
    return uval >> exponent

def s13(c):
    return c - 0x2000 if c & 0x1000 else c

class Dsp:
    def __init__(self, prog, coef, madrs, rbl_words=32768, ct0=1):
        self.p = [((x >> 48) & 0xFFFF, (x >> 32) & 0xFFFF, (x >> 16) & 0xFFFF, x & 0xFFFF) for x in prog]
        self.coef = list(coef) + [0] * (128 - len(coef))
        self.madrs = list(madrs) + [0] * (64 - len(madrs))
        self.RBL = rbl_words - 1
        self.ct = ct0
        self.temp = [0] * 128
        self.mems = [0] * 32
        self.mixs = [0] * 16
        self.ef = [0] * 16
        self.ring = [0] * 65536
        self.mem_writes = []
        self.stopped = all(w == (0, 0, 0, 0) for w in self.p)

    def sample(self):
        ACC = 0; SHIFTED = 0; FRC = 0; Y_REG = 0; ADRS = 0
        MEMVAL = [0] * 4
        for step, (a, b, c, d) in enumerate(self.p):
            TRA = (a >> 9) & 0x7F; TWT = a & 0x100; TWA = (a >> 1) & 0x7F
            XSEL = b & 0x8000; YSEL = (b >> 13) & 3; IRA = (b >> 7) & 0x3F; IWT = b & 0x40; IWA = (b >> 1) & 0x1F
            TABLE = c & 0x8000; MWT = c & 0x4000; MRD = c & 0x2000; EWT = c & 0x1000; EWA = (c >> 8) & 0xF
            ADRL = c & 0x80; FRCL = c & 0x40; SHIFT = (c >> 4) & 3; YRL = c & 8; NEGB = c & 4; ZERO = c & 2; BSEL = c & 1
            MASA = (d >> 9) & 0x3F; ADREB = d & 0x100; NXADR = d & 0x80
            if IRA <= 0x1F:
                INPUTS = self.mems[IRA]
            elif IRA <= 0x2F:
                INPUTS = self.mixs[IRA - 0x20] << 4
            else:
                INPUTS = 0
            if IWT:
                self.mems[IWA] = MEMVAL[step & 3]
            tidx = (TRA + self.ct) & 0x7F
            if not ZERO:
                B = ACC if BSEL else self.temp[tidx]
                if NEGB:
                    B = -B
            else:
                B = 0
            X = INPUTS if XSEL else self.temp[tidx]
            if YSEL == 0: Y = FRC
            elif YSEL == 1: Y = s13(self.coef[step])
            elif YSEL == 2: Y = Y_REG >> 11
            else: Y = (Y_REG >> 4) & 0xFFF
            if YRL:
                Y_REG = INPUTS
            SHIFTED = ACC if SHIFT in (0, 3) else ACC << 1
            if SHIFT < 2:
                SHIFTED = max(-0x800000, min(0x7FFFFF, SHIFTED))
            ACC = ((X * Y) >> 12) + B
            if TWT:
                self.temp[(TWA + self.ct) & 0x7F] = SHIFTED
            if FRCL:
                FRC = (SHIFTED & 0xFFF) if SHIFT == 3 else (SHIFTED >> 11)
            if step & 1 and (MRD or MWT):
                addr = self.madrs[MASA]
                if ADREB: addr += ADRS & 0xFFF
                if NXADR: addr += 1
                if not TABLE:
                    addr = (addr + self.ct) & self.RBL
                else:
                    addr &= 0xFFFF
                nofl = d & 0x8000
                if MRD:
                    w = self.ring[addr]
                    MEMVAL[(step + 2) & 3] = ((w - 0x10000 if w & 0x8000 else w) << 8) if nofl else unpack(w)
                if MWT:
                    self.ring[addr] = ((SHIFTED >> 8) & 0xFFFF) if nofl else pack(SHIFTED)
                    self.mem_writes.append(addr)
            if ADRL:
                ADRS = (SHIFTED >> 12) if SHIFT == 3 else (INPUTS >> 16)
            if EWT:
                self.ef[EWA] = SHIFTED >> 8
        self.ct -= 1
        if self.ct == 0:
            self.ct = self.RBL + 1
        self.mixs = [0] * 16

# ---------------------------------------------------------------- the reverb + encode program
NSTEPS = 44
# TEMP slots, spaced by 2 so the "previous sample" read (slot + 1) never meets another slot
F = [0, 2, 4, 6]; SLOT_S = 8; SLOT_Y1 = 10; SLOT_T = 12
# MIXS buses (bus index = voice ISEL): 0 reverb feed, 1 Cs, 2 Ls, 3 Rs
BUS_FEED, BUS_CS, BUS_LS, BUS_RS = 0, 1, 2, 3
# MADRS slots
M_WPRE, M_RPRE, M_RC, M_WC, M_RAP1, M_WAP1, M_RAP2, M_WAP2 = 0, 1, 2, 6, 10, 11, 12, 13
NMADRS = 14

def program():
    s = [ins() for _ in range(NSTEPS)]
    # predelay: x * gpre into the ring (step 1 writes, step 3 reads back Dpre words later)
    s[0] = ins(XSEL=1, IRA=0x20 + BUS_FEED, YSEL=1, ZERO=1)
    s[1] = ins(MWT=1, MASA=M_WPRE)
    s[3] = ins(MRD=1, MASA=M_RPRE)
    s[5] = ins(IWT=1, IWA=0)                               # predelayed x lands in MEMS[0]
    # four damped combs, t = 8, 12, 16, 20
    for i in range(4):
        t = 8 + 4 * i
        if t - 3 != 5:
            pass
        s[t - 3] = merge(s[t - 3], ins(MRD=1, MASA=M_RC + i))
        s[t - 1] = merge(s[t - 1], ins(IWT=1, IWA=1 + i))
        s[t]     = ins(XSEL=1, IRA=1 + i, YSEL=1, ZERO=1)                                   # r * g(1-d)
        s[t + 1] = ins(TRA=F[i] + 1, YSEL=1, BSEL=1)                                        # + f'prev * d  = f'
        s[t + 2] = ins(XSEL=1, IRA=0, YSEL=1, BSEL=1, TWT=1, TWA=F[i])                      # + x * gin = L ; store f'
        s[t + 3] = merge(s[t + 3], ins(MWT=1, MASA=M_WC + i))                               # write L
    # sum of the four f' (steps 24..27)
    for i in range(4):
        s[24 + i] = merge(s[24 + i], ins(TRA=F[i], YSEL=1, ZERO=1 if i == 0 else 0, BSEL=0 if i == 0 else 1))
    s[25] = merge(s[25], ins(MRD=1, MASA=M_RAP1))
    s[27] = merge(s[27], ins(MRD=1, MASA=M_RAP2, IWT=1, IWA=5))
    # all-pass 1: v = S + g u ; y1 = (1-g^2) u - g S
    s[28] = ins(XSEL=1, IRA=5, YSEL=1, BSEL=1, TWT=1, TWA=SLOT_S)
    s[29] = ins(XSEL=1, IRA=5, YSEL=1, ZERO=1, MWT=1, MASA=M_WAP1, IWT=1, IWA=6)
    s[30] = ins(TRA=SLOT_S, YSEL=1, BSEL=1)
    # all-pass 2 on y1 (u2 in MEMS[6])
    s[31] = ins(XSEL=1, IRA=6, YSEL=1, BSEL=1, TWT=1, TWA=SLOT_Y1)
    s[32] = ins(YSEL=1, BSEL=1)                                                            # pass: ACC = v2 (COEF 0)
    s[33] = ins(XSEL=1, IRA=6, YSEL=1, ZERO=1, MWT=1, MASA=M_WAP2)
    s[34] = ins(TRA=SLOT_Y1, YSEL=1, BSEL=1)                                               # ACC = T (mono tail)
    # encode: Lt = -.707 Cs - .8718 Ls - .4899 Rs - T ; Rt = +.707 Cs + .4899 Ls + .8718 Rs + T
    s[35] = ins(XSEL=1, IRA=0x20 + BUS_CS, YSEL=1, ZERO=1, TWT=1, TWA=SLOT_T)
    s[36] = ins(XSEL=1, IRA=0x20 + BUS_LS, YSEL=1, BSEL=1)
    s[37] = ins(XSEL=1, IRA=0x20 + BUS_RS, YSEL=1, BSEL=1)
    s[38] = ins(TRA=SLOT_T, YSEL=1, BSEL=1)
    s[39] = ins(XSEL=1, IRA=0x20 + BUS_CS, YSEL=1, ZERO=1, EWT=1, EWA=0)
    s[40] = ins(XSEL=1, IRA=0x20 + BUS_LS, YSEL=1, BSEL=1)
    s[41] = ins(XSEL=1, IRA=0x20 + BUS_RS, YSEL=1, BSEL=1)
    s[42] = ins(TRA=SLOT_T, YSEL=1, BSEL=1)
    s[43] = ins(EWT=1, EWA=1)
    return [nofl(x) for x in s]

def nofl(x):
    """Every memory step uses the 16-bit LINEAR format (NOFL = 1): a zeroed ring then reads as silence. In the float format a raw 0x0000 reads back
    as a large value (flycast model: exponent 0 with implicit bit), so a zeroed ring would not be silent. Float vs linear on the chip is UNVERIFIED."""
    return x | (1 << 15) if x & ((1 << 29) | (1 << 30)) else x

def merge(a, b):
    """OR two instructions; refuse when both set the same field (a clash is a program bug)"""
    if a & b:
        raise SystemExit("MPRO field clash: %016x %016x" % (a, b))
    return a | b

# sign-only encode weights (Cs: -.707/+.707, Ls: -.8718/+.4899, Rs: -.4899/+.8718)
ENC = dict(cs=0.707, ls=(0.8718, 0.4899), rs=(0.4899, 0.8718))

PRESETS = [
    # name, rt60 s, predelay words, comb delays, damping d, allpass delays, tail gain, input gain
    dict(name="closet",   rt=0.2, pre=1,    comb=[229, 271, 313, 359],     d=0.20, ap=[113, 79],  tail=0.9, gin=0.9),
    dict(name="corridor", rt=0.5, pre=1,    comb=[733, 877, 1051, 1229],   d=0.30, ap=[225, 341], tail=0.9, gin=0.9),
    dict(name="hall",     rt=1.8, pre=1764, comb=[1559, 1873, 2237, 2699], d=0.55, ap=[341, 556], tail=0.9, gin=0.9),
    dict(name="carpet",   rt=1.0, pre=1,    comb=[1051, 1277, 1531, 1823], d=0.75, ap=[225, 341], tail=0.9, gin=0.9),
    dict(name="wood",     rt=1.0, pre=1,    comb=[1051, 1277, 1531, 1823], d=0.40, ap=[225, 341], tail=0.9, gin=0.9),
    dict(name="tile",     rt=1.0, pre=1,    comb=[1051, 1277, 1531, 1823], d=0.25, ap=[225, 341], tail=0.9, gin=0.9),
    dict(name="metal",    rt=1.0, pre=1,    comb=[1051, 1277, 1531, 1823], d=0.20, ap=[225, 341], tail=0.9, gin=0.9),
]
P_CLOSET, P_CORRIDOR, P_HALL, P_CARPET, P_WOOD, P_TILE, P_METAL = range(7)
AP_G = 0.5
RT_TRIM = 1.2    # host model measures about 0.8 x the design RT (damping, all-pass); trimmed so the model lands near the script RT. A capture replaces this.
COMB_SUM = 0.5

def preset_data(p):
    coef = [0] * NSTEPS
    coef[0] = K(0.9)                                              # predelay input gain
    madrs = [0] * NMADRS
    pos = 0
    madrs[M_WPRE] = pos; madrs[M_RPRE] = pos + p["pre"]; pos += p["pre"] + 1
    for i, D in enumerate(p["comb"]):
        t = 8 + 4 * i
        g = 10 ** (-3.0 * D / (FS * p["rt"] * RT_TRIM))
        coef[t] = K(g * (1 - p["d"])); coef[t + 1] = K(p["d"]); coef[t + 2] = K(p["gin"])
        madrs[M_WC + i] = pos; madrs[M_RC + i] = pos + D; pos += D + 1
    for i in range(4):
        coef[24 + i] = K(COMB_SUM)
    for j, (D, base, mr, mw) in enumerate(zip(p["ap"], (28, 31), (M_RAP1, M_RAP2), (M_WAP1, M_WAP2))):
        g = AP_G
        if j == 0:
            coef[28] = K(g); coef[29] = K(1 - g * g); coef[30] = K(-g)
        else:
            coef[31] = K(g); coef[33] = K(1 - g * g); coef[34] = K(-g)
        madrs[mw] = pos; madrs[mr] = pos + D; pos += D + 1
    coef[35] = K(-ENC["cs"]); coef[36] = K(-ENC["ls"][0]); coef[37] = K(-ENC["rs"][0]); coef[38] = K(-p["tail"])
    coef[39] = K(ENC["cs"]);  coef[40] = K(ENC["ls"][1]);  coef[41] = K(ENC["rs"][1]);  coef[42] = K(p["tail"])
    assert pos < 32768, (p["name"], pos)
    return coef, madrs, pos

# probes: TABLE = 1 writes at RBP + MADRS (RBP-relative, no ring counter; flycast dsp_interp.cpp adds RBP after the TABLE branch, REPORTED) for the relative test and the ring base unit; TABLE = 0 adds the ring counter for the ring length
def probe_program(table):
    return [ins(XSEL=0, TRA=0, YSEL=1, ZERO=1), nofl(ins(MWT=1, TABLE=1 if table else 0, MASA=0))]
PROBE_TEMP = 0x123456            # 24 bit marker in all 128 TEMP words
PROBE_COEF = K(0.5)
PROBE_MADRS_REL = 0x6000         # TABLE = 1 test: marker lands 0xC000 bytes into the ring (and, if TABLE = 1 were absolute, at 0xC000 in the unused program area of the KOS driver)

# ---------------------------------------------------------------- host checks
def run_checks():
    out = {}
    prog = program()
    # encode DC gains
    coef, madrs, _ = preset_data(PRESETS[0])
    for name, bus, want in (("Cs", BUS_CS, (-0.707, 0.707)), ("Ls", BUS_LS, (-0.8718, 0.4899)), ("Rs", BUS_RS, (-0.4899, 0.8718))):
        d = Dsp(prog, coef, madrs)
        for _ in range(8):
            d.mixs[bus] = 8000 << 4
            d.sample()
            d.mixs = [0] * 16
        d.mixs[bus] = 8000 << 4
        d.sample()
        lt, rt = d.ef[0] / 8000.0, d.ef[1] / 8000.0
        print("encode %s: Lt %.4f Rt %.4f (want %.4f %.4f)" % (name, lt, rt, want[0], want[1]))
        assert abs(lt - want[0]) < 0.01 and abs(rt - want[1]) < 0.01
    # impulse response per preset: RT60 and stability. The tail T is +Rt (Cs/Ls/Rs idle)
    for p in PRESETS:
        coef, madrs, words = preset_data(p)
        d = Dsp(prog, coef, madrs)
        n = int(FS * min(6.0, p["rt"] * 1.3 + 0.3))
        env = []
        peak = 0
        for i in range(n):
            if i == 0:
                d.mixs[BUS_FEED] = 31000 << 4
            d.sample()
            env.append(d.ef[1])
            peak = max(peak, abs(d.ef[1]))
        win = int(FS * 0.025)
        e = [10 * math.log10(sum(v * v for v in env[k:k + win]) / win + 1e-9) for k in range(0, n - win, win)]
        top = max(e)
        # fit the decay between -5 and -35 dB under the first strong window
        pts = [(k * win / FS, v - top) for k, v in enumerate(e) if -30 < v - top < -4 and k * win / FS > 0.02 and v > 0]
        rt = None
        if len(pts) > 3:
            mx = sum(x for x, _ in pts) / len(pts); my = sum(y for _, y in pts) / len(pts)
            sl = sum((x - mx) * (y - my) for x, y in pts) / max(1e-9, sum((x - mx) ** 2 for x, _ in pts))
            rt = -60.0 / sl if sl < 0 else None
        end = e[-1] - top
        print("preset %-8s want RT %.2f s, model RT %s s, peak %d of 32767, end %.1f dB, ring words used %d of 32768" %
              (p["name"], p["rt"], ("%.2f" % rt) if rt else "n/a", peak, end, words))
        assert peak < 32000
    return out

# wet:dry per preset, host model (ESTIMATE, not the chip). Reproduce: python tools/knockgen.py --check (needs the staged clips build/disc/KNOCK.PCM and DOOR.PCM, never in git; skipped without them).
# Dry = the clip at C (0.707 per channel); wet = Lt and Rt tail of the feed voice at the given send step (3 dB per step under 15). Tail = time to -40 dB under its own peak, DC removed.
# OLD holds the values before the b3 listening test (hall RT 2.5 d 0.35, tile d 0.15, metal d 0.05), so the 6 dB send step and the damping change show apart.
OLD = dict(hall=(2.5, 0.35), tile=(1.0, 0.15), metal=(1.0, 0.05))

def _clip(path):
    b = open(path, "rb").read()
    x = [int.from_bytes(b[i:i + 2], "little", signed=True) for i in range(0, len(b) - 1, 2)]
    out = []
    for i, v in enumerate(x):                                     # 22050 -> 44100 Hz, linear
        out += [v, (v + (x[i + 1] if i + 1 < len(x) else 0)) // 2]
    return out

def _lp250(x, poles=2):
    a = 1 - math.exp(-2 * math.pi * 250.0 / FS)
    for _ in range(poles):
        st = 0.0; o = []
        for v in x:
            st += a * (v - st); o.append(st)
        x = o
    return [int(v) for v in x]

def _wetdry(p, x, imxl, ref_x, door=False):
    prog = program()
    coef, madrs, _ = preset_data(p)
    d = Dsp(prog, coef, madrs)
    g = 10 ** ((-(15 - imxl) * 3 - (15 if door else 0)) / 20.0)   # door: feed TL about -15 dB (TL_OCC working value)
    xs = _lp250(x) if door else x
    n = len(xs) + int(FS * (p["rt"] * 2.0 + 1.0))
    L = []; R = []
    for i in range(n):
        d.mixs[BUS_FEED] = int((xs[i] if i < len(xs) else 0) * g) << 4
        d.sample()
        L.append(d.ef[0]); R.append(d.ef[1])
    ew = sum(a * a + b * b for a, b in zip(L, R))
    ed = sum((0.707 * v) ** 2 * 2 for v in ref_x)
    n0 = int(FS * 0.25)
    dl = sum(L[-n0:]) / n0; dr = sum(R[-n0:]) / n0
    win = int(FS * 0.025)
    e = [sum((L[j] - dl) ** 2 + (R[j] - dr) ** 2 for j in range(i, i + win)) / win for i in range(0, n - win, win)]
    pk = max(e); ipk = e.index(pk)
    last = max(i for i, v in enumerate(e) if i >= ipk and 10 * math.log10(v / pk + 1e-12) > -40)
    return 10 * math.log10(ew / ed), (last + 1) * win / FS

def wetdry_check(here):
    kp = os.path.join(here, "..", "build", "disc", "KNOCK.PCM"); dp = os.path.join(here, "..", "build", "disc", "DOOR.PCM")
    if not (os.path.exists(kp) and os.path.exists(dp)):
        print("wet:dry check skipped: staged clips build/disc/KNOCK.PCM, DOOR.PCM not found")
        return
    kn = _clip(kp); dr = _clip(dp)
    print("wet:dry (host model ESTIMATE): preset, RT, damping d, send step -> wet energy vs dry knock at C, tail to -40 dB")
    for p in PRESETS:
        cases = []
        if p["name"] in OLD:
            rt0, d0 = OLD[p["name"]]
            cases += [(dict(p, rt=rt0, d=d0), 13, "old"), (dict(p, rt=rt0, d=d0), 11, "old"), (p, 13, "new")]
        if p["name"] == "hall" or p["name"] not in OLD:
            cases.append((p, HALL_IMXL if p["name"] == "hall" else FEED_IMXL, "NEW" if p["name"] == "hall" else "now"))
        for q, imxl, tag in cases:
            wd, tl_s = _wetdry(q, kn, imxl, kn)
            print("  %-8s %-3s RT %.1f d %.2f send %2d : %+5.1f dB, tail %.2f s" % (p["name"], tag, q["rt"], q["d"], imxl, wd, tl_s))
    for tag, q, imxl in (("old", dict(PRESETS[P_HALL], rt=OLD["hall"][0], d=OLD["hall"][1]), 13), ("NEW", PRESETS[P_HALL], HALL_IMXL)):
        wd, tl_s = _wetdry(q, dr, imxl, dr, door=True)
        print("  door closed (250 Hz 2-pole, feed -15 dB) hall %-3s RT %.1f d %.2f send %2d : %+5.1f dB vs the open door knock" % (tag, q["rt"], q["d"], imxl, wd))   # no tail time: the faint tail sits on the model floor

# ---------------------------------------------------------------- script
# tl step in dB: D4 DISPUTED (0x10 = 3 dB or 6 dB). 6 dB per 0x10 -> 0.375 dB a step; the capture decides.
TL_STEP_DB = 0.375
TL_OCC = 0x28           # occlusion working value, about -15 dB at 6 dB per 0x10
FEED_IMXL = 13          # reverb feed send level (3 dB per step under 15), tuned by ear / capture later
HALL_IMXL = 11          # hall feed 6 dB lower: in the b3 listening test the hall tail sat on top of the listener and ran very long. Host model (run --check, wetdry_check): send 13 -> 11 alone is -6.0 dB, RT 1.8 and d 0.55 alone -1.8 dB and 2.22 -> 1.52 s tail
CUR_IMXL = [FEED_IMXL]  # send level of the room the last preset() selected

def db(g):
    return -20 * math.log10(g) if g > 0 else 999

def pan_codes(x):
    """x -1 (hard left) .. +1 (hard right) -> (DISDL, DIPAN) of the direct send, equal power, 3 dB steps. DIPAN attenuates the opposite side only."""
    x = max(-1.0, min(1.0, x))
    th = (x + 1) * math.pi / 4
    gl, gr = math.cos(th), math.sin(th)
    lo, hi = min(gl, gr), max(gl, gr)
    r = lo / hi if hi > 0 else 0
    k = 15 if r < 1e-4 else min(15, int(round(db(r) / 3)))
    disdl = 15 - int(round(10 * math.log10(1 + (10 ** (-3 * k / 20)) ** 2 if k < 15 else 1) / 3 if k < 15 else 0))
    disdl = max(1, min(15, disdl))
    if abs(x) < 0.02:
        return disdl, 0
    return disdl, (k if x > 0 else 0x10 | k)

def step_gain(g):
    """linear gain -> 3 dB step count below 15 (0 = mute)"""
    if g <= 0.0:
        return 0
    v = 15 - int(round(db(g) / 3))
    return max(0, min(15, v))

def flv(hz):
    f = 1 - math.exp(-2 * math.pi * hz / FS)
    fi = max(1, min(8191, int(round(f * 8192))))
    s = 12 - int(math.floor(math.log2(fi)))
    s = max(0, min(31, s))
    m = int(round(fi * (1 << s) / 16.0)) - 256
    m = max(0, min(255, m))
    return (((s ^ 0x1F) & 0x1F) << 8) | m

def voice(on=0, disdl=0, dipan=0, tl=0, isel=0, imxl=0, adl=0, adp=0, flv_=0):
    return dict(on=on, disdl=disdl, dipan=dipan, tl=tl, isel=isel, imxl=imxl, adl=adl, adp=adp, flv=flv_)

def place(az, tl=0, flv_=0, direct_mute=False):
    """az degrees: 0 centre, -30 left, +30 right, +-180 behind. Returns (voices[2], meter lt, rt, alt lt, alt rt)"""
    v0 = voice(); v1 = voice()
    lt = rt = alt_lt = alt_rt = 0.0
    a = abs(az)
    side = -1 if az < 0 else 1
    if a <= 30 or (a < 90 and False):
        x = az / 30.0
        dl, dp = pan_codes(x)
        th = (max(-1, min(1, x)) + 1) * math.pi / 4
        v0 = voice(1, 0 if direct_mute else dl, dp, tl, 0, 0, flv_=flv_)
        lt, rt = (0, 0) if direct_mute else (math.cos(th), math.sin(th))
        alt_lt, alt_rt = lt, rt
    else:
        t = min(1.0, (a - 30) / 150.0)
        gf, gr = math.cos(t * math.pi / 2), math.sin(t * math.pi / 2)
        bus = BUS_CS if t >= 0.999 else (BUS_LS if side < 0 else BUS_RS)
        if t < 0.999:
            dl, dp = pan_codes(-1.0 if side < 0 else 1.0)
            dl = step_gain(gf)
            v0 = voice(1, 0 if direct_mute else dl, dp, tl, 0, 0, flv_=flv_)
            lt, rt = (gf, 0) if side < 0 else (0, gf)
            if direct_mute:
                lt = rt = 0
        im = step_gain(gr)
        # encoder OFF fold: the surround voice plays direct on its own side (Cs: centre)
        if bus == BUS_CS:
            alt_dl, alt_dp = pan_codes(0.0)
            alt_dl = max(1, im - 1)
            w = (ENC["cs"], ENC["cs"]); sgn_l, sgn_r = -1, 1
            lt += -ENC["cs"] * gr; rt += ENC["cs"] * gr
            alt_lt += 0.707 * gr; alt_rt += 0.707 * gr
        elif bus == BUS_LS:
            alt_dl, alt_dp = im, 0x1F
            lt += -ENC["ls"][0] * gr; rt += ENC["ls"][1] * gr
            alt_lt += gr + (gf if not direct_mute else 0)
        else:
            alt_dl, alt_dp = im, 0x0F
            lt += -ENC["rs"][0] * gr; rt += ENC["rs"][1] * gr
            alt_rt += gr + (gf if not direct_mute else 0)
        if t >= 0.999:
            v0 = voice(1, 0, 0, tl, bus, im, alt_dl, alt_dp, flv_)
        else:
            v1 = voice(1, 0, 0, tl, bus, im, alt_dl, alt_dp, flv_)
    return [v0, v1], lt, rt, alt_lt, alt_rt

OPS = dict(KNOCK=0, PRESET=1, FXFADE=2, END=3)
ACTS = []
CUES = []

def knock(t_ms, az, sample=0, feed=False, level=255, tl=0, freq=22050, flv_=0, direct_mute=False, cue_az=None, tl_feed=0):
    vs, lt, rt, alt_lt, alt_rt = place(az, tl, flv_, direct_mute)
    fv = voice(1, 0, 0, tl_feed, BUS_FEED, CUR_IMXL[0] if feed else 0, flv_=flv_) if feed else voice()
    ACTS.append(dict(t=t_ms, op=OPS["KNOCK"], sample=sample, preset=0, freq=freq,
                     m=(int(round(lt * 1000)), int(round(rt * 1000)), int(round(alt_lt * 1000)), int(round(alt_rt * 1000))),
                     v=[vs[0], vs[1], fv]))
    CUES.append((t_ms, 0, 0, level, int(round(10 * (az if cue_az is None else cue_az))), 0))

def preset(t_ms, p):
    CUR_IMXL[0] = HALL_IMXL if p == P_HALL else FEED_IMXL
    ACTS.append(dict(t=t_ms, op=OPS["PRESET"], sample=0, preset=p, freq=0, m=(0, 0, 0, 0), v=[voice(), voice(), voice()]))

def fxfade(t_ms):
    ACTS.append(dict(t=t_ms, op=OPS["FXFADE"], sample=0, preset=0, freq=0, m=(0, 0, 0, 0), v=[voice(), voice(), voice()]))

def end(t_ms):
    ACTS.append(dict(t=t_ms, op=OPS["END"], sample=0, preset=0, freq=0, m=(0, 0, 0, 0), v=[voice(), voice(), voice()]))

def ease(u):
    return (1 - math.cos(math.pi * u)) / 2

def build_script():
    rnd = random.Random(7)
    S = 22050
    # 1a dry circle: C, L, R, S, 3 s a slot, two knocks a slot
    for k, az in enumerate((0, -30, 30, 180)):
        for j in (0, 1):
            knock(1000 + 3000 * k + 1500 * j, az)
    # 1b hops L -> C -> R, 12 knocks every 0.5 s, +-1.5 dB, +-2 % pitch (fixed seed, same every run)
    for i in range(12):
        x = -1 + 2 * i / 11.0
        u1, u2 = rnd.uniform(-1, 1), rnd.uniform(-1, 1)
        tl = max(0, int(round(4 + 4 * u1)))
        knock(14000 + 500 * i, 30 * x, tl=tl, freq=int(round(S * (1 + 0.02 * u2))))
    # 1c arc C -> L -> S, 8 knocks; 0:25 the screen fades to black over 1 s (KS_FADE)
    CUES.append((25000, 1000, 3, 0, 0, 0))
    for k in range(8):
        knock(21000 + 500 * k, -180.0 * k / 7)
    # 2a closet
    knock(25500, 0, feed=True); knock(27500, 0, feed=True)
    CUES.append((30000, 1000, 2, 0, 0, 0)); fxfade(29920); preset(29930, P_CORRIDOR)
    # 2b corridor
    for t in (31500, 33500, 35500):
        knock(t, 0, feed=True)
    CUES.append((37000, 1000, 2, 0, 0, 0)); fxfade(36920); preset(36930, P_HALL)
    # 2c hall, 40 ms predelay is in the preset
    knock(38500, 0, feed=True); knock(42500, 0, feed=True)   # 42.5 s (was 41.5): the 1.5 s tail of the first knock ends before the second
    fxfade(44920); preset(44930, P_CARPET)
    # 3 materials, fixed mid room, knock at C
    for n, (t0, p) in enumerate(((45000, P_CARPET), (51000, P_WOOD), (57000, P_TILE), (63000, P_METAL))):
        if n:
            CUES.append((t0 - 1000, 1000, 2, 0, 0, 0)); fxfade(t0 - 1080); preset(t0 - 1070, p)
        knock(t0 + 500, 0, feed=True); knock(t0 + 2500, 0, feed=True)
    fxfade(67920); preset(67930, P_HALL)
    # 4a door closed: direct muted, tail only, 250 Hz, -15 dB working value. Door sample (thunk).
    f250 = flv(250)
    CUES.append((68000, 6000, 1, 0, 250, 250))
    for t in (68500, 70500, 72500):
        knock(t, -30, sample=1, feed=True, flv_=f250, direct_mute=True, tl_feed=TL_OCC)
    # 4b door opens: log ramp 250 Hz -> 16 kHz over 4 s, the knock slides to C and rises in level
    CUES.append((74000, 4000, 1, 0, 250, 16000))
    for k in range(8):
        u = 0.5 * k / 4.0
        hz = 250 * (16000 / 250.0) ** u
        az = -30 * (1 - ease(u))
        tl = int(round(TL_OCC * (1 - u)))
        knock(74000 + 500 * k, az, sample=1, feed=True, flv_=flv(hz), tl=tl, tl_feed=int(round(TL_OCC * (1 - u))))
    # 4c open, full band
    knock(78000, 0, sample=1, feed=True); knock(80000, 0, sample=1, feed=True)
    # 4d turn 180 deg left at 45 deg/s eased over 4 s, knocks every 0.5 s
    for k in range(8):
        u = 0.5 * k / 4.0
        knock(82000 + 500 * k, -180 * ease(u), sample=1, feed=True)
    # 4e behind
    knock(86500, 180, sample=1, feed=True); knock(87500, 180, sample=1, feed=True)
    # end: reverb send 0, one dry knock, silence
    fxfade(87920)
    knock(88500, 0)
    CUES.append((88000, 2000, 4, 0, 0, 0))
    end(90000)
    ACTS.sort(key=lambda a: a["t"])
    CUES.sort(key=lambda c: c[0])

# ---------------------------------------------------------------- emit
# Spike mode schedule: the self-timed measurement run the showcase build carries (pad combo, never the default path). Times are ms from the run's t = 0.
# One capture start covers it all: three marker knocks open and close it, tools/spike_analyze.py finds them and reads every other time from SPIKE_INFO below.
# Blocks: 1 timing (silent, no knock), 2 TL steps (AICA-052) then DIPAN steps (AICA-050, same LEVEL word on screen), 3 cutoff codes (AICA-062), 4 reverb per preset (model RT check), 5 end.
SPIKE_SOFT_TL = 0x20     # every spike knock 12 dB under the Knock demo's level (-12 dB at the working 0.375 dB a unit): the run is soft, announced by the gate screen
SPIKE_TL = (0x00, 0x10, 0x20, 0x40, 0x80)
SPIKE_PAN = (0x00, 0x04, 0x08, 0x0F, 0x14, 0x18, 0x1F)      # DIPAN codes at DISDL 15: centre, right 4 and 8 steps and full, left the same
SPIKE_HZ = (250, 600, 2000, 5000)       # 5 kHz, not 16 kHz: the clips are 22,050 Hz mono, nothing above 11 kHz to measure with
SPIKE_SLOT_MS = (1000, 1500, 3000, 2200, 2200, 2200, 2200)      # per preset: swap, knock 300 ms later, wait for the tail
SPIKE_MARK_MS = (1000, 1500, 2000)
SPIKE_INFO = []     # (t_ms, kind, value): kind 'mark', 'tl', 'pan', 'hz', 'room'; value = marker index, TL code, DIPAN code, Hz (0 = open), preset index
SPIKE_BLOCKS = []   # (t_ms, block id) as the screen announces them

def build_spike():
    global ACTS, CUES
    sa, sc = ACTS, CUES
    ACTS, CUES = [], []
    SPIKE_INFO.clear(); SPIKE_BLOCKS.clear()
    CUR_IMXL[0] = FEED_IMXL
    SPIKE_BLOCKS.append((0, 1))
    SPIKE_BLOCKS.append((SPIKE_MARK_MS[0], 2))                  # the markers and the TL block
    for i, t in enumerate(SPIKE_MARK_MS):
        knock(t, 0); SPIKE_INFO.append((t, "mark", i))
    t = 4000
    for tl in SPIKE_TL:
        knock(t, 0, tl=tl); SPIKE_INFO.append((t, "tl", tl)); t += 1000
    knock(t, 0, tl=0); SPIKE_INFO.append((t, "tl", 0))          # TL 0 again: drift check
    t += 1000
    for code in SPIKE_PAN:                                      # data only: the knock's direct voice with the DIPAN code as given
        knock(t, 0); ACTS[-1]["v"][0].update(disdl=15, dipan=code); SPIKE_INFO.append((t, "pan", code)); t += 1000
    t += 1000
    SPIKE_BLOCKS.append((t - 500, 3))
    for hz in SPIKE_HZ:
        knock(t, 0, flv_=flv(hz)); SPIKE_INFO.append((t, "hz", hz)); t += 1000
    knock(t, 0); SPIKE_INFO.append((t, "hz", 0)); t += 2000     # open filter reference
    SPIKE_BLOCKS.append((t - 500, 4))
    for i, slot in enumerate(SPIKE_SLOT_MS):
        if i:
            fxfade(t - 80); preset(t, (P_CLOSET, P_CORRIDOR, P_HALL, P_CARPET, P_WOOD, P_TILE, P_METAL)[i]); t += 300
        knock(t, 0, feed=True); SPIKE_INFO.append((t, "room", i))
        t += slot - (300 if i else 0)
    t += 1000
    SPIKE_BLOCKS.append((t - 500, 5))
    for d in SPIKE_MARK_MS:
        tt = t + d - SPIKE_MARK_MS[0]
        knock(tt, 0); SPIKE_INFO.append((tt, "mark", 3 + SPIKE_MARK_MS.index(d)))
    end(t + 4000)
    for a in ACTS:                                              # soft cap: every voice of every spike knock SPIKE_SOFT_TL quieter (rule: no loud sound);
        if a["op"] == OPS["KNOCK"]:                             # the analysis is relative (TL vs TL 0x00, R vs L, cutoff vs open, decay slope), so the offset cancels
            for v in a["v"]:
                if v["on"]:
                    v["tl"] = min(255, v["tl"] + SPIKE_SOFT_TL)
    out = ACTS
    ACTS, CUES = sa, sc
    return out

def emit(path, core_path):
    prog = program()
    cs, ms = [], []
    for p in PRESETS:
        c, m, _ = preset_data(p)
        cs.append(c); ms.append(m)
    C = []                                                      # engine half: src/core/al_dsp_data.c
    C.append("/* GENERATED by tools/knockgen.py. Do not edit by hand. The DSP program, boot probe programs and sample edge fade of the Audio Lab engine. No disc data. */")
    C.append('#include "al_dsp_data.h"')
    C.append("")
    C.append("const uint64_t al_mpro[AL_DSP_STEPS] = {")
    for i in range(0, NSTEPS, 2):
        C.append("    " + ", ".join("0x%016XULL" % prog[j] for j in range(i, min(i + 2, NSTEPS))) + ",")
    C.append("};")
    C.append("const uint16_t al_fade[AL_FADE_N] = { %s };" % ", ".join(str(int(round(32767 * 0.5 * (1 - math.cos(math.pi * (i + 0.5) / FADE_N))))) for i in range(FADE_N)))
    C.append("const uint64_t al_probe_mpro[2] = { 0x%016XULL, 0x%016XULL };" % tuple(probe_program(False)))
    C.append("const uint64_t al_probe_mpro_rel[2] = { 0x%016XULL, 0x%016XULL };" % tuple(probe_program(True)))
    with open(core_path, "w", newline="\n") as f:
        f.write("\n".join(C) + "\n")
    L = []                                                      # demo half: src/demo/knock/knock_data.c
    L.append("/* GENERATED by tools/knockgen.py. Do not edit by hand. The room presets, script actions and cues of the Knock demo (the DSP program is in al_dsp_data.c). No disc data. */")
    L.append('#include "knock_data.h"')
    L.append("")
    L.append("const uint16_t ks_coef[KS_PRESETS][AL_DSP_STEPS] = {")
    for p, c in zip(PRESETS, cs):
        L.append("    /* %s */ { %s }," % (p["name"], ", ".join("0x%04X" % x for x in c)))
    L.append("};")
    L.append("const uint16_t ks_madrs[KS_PRESETS][AL_DSP_MADRS] = {")
    for p, m in zip(PRESETS, ms):
        L.append("    /* %s */ { %s }," % (p["name"], ", ".join("0x%04X" % x for x in m)))
    L.append("};")
    L.append("")
    L.append("const ka_t ks_acts[] = {")
    for a in ACTS:
        vs = ", ".join("{%d,%d,%d,%d,%d,%d,%d,%d,0x%04X}" % (v["on"], v["disdl"], v["dipan"], v["tl"], v["isel"], v["imxl"], v["adl"], v["adp"], v["flv"]) for v in a["v"])
        L.append("    { %d, %d, %d, %d, %d, {%d,%d,%d,%d}, { %s } }," % (a["t"], a["op"], a["sample"], a["preset"], a["freq"], *a["m"], vs))
    L.append("};")
    L.append("const uint16_t ks_act_count = %d;" % len(ACTS))
    L.append("")
    L.append("const ka_t ks_spike[] = {")
    for a in SPIKE_ACTS:
        vs = ", ".join("{%d,%d,%d,%d,%d,%d,%d,%d,0x%04X}" % (v["on"], v["disdl"], v["dipan"], v["tl"], v["isel"], v["imxl"], v["adl"], v["adp"], v["flv"]) for v in a["v"])
        L.append("    { %d, %d, %d, %d, %d, {%d,%d,%d,%d}, { %s } }," % (a["t"], a["op"], a["sample"], a["preset"], a["freq"], *a["m"], vs))
    L.append("};")
    L.append("const uint16_t ks_spike_count = %d;" % len(SPIKE_ACTS))
    L.append("const uint32_t ks_spike_block[][2] = { %s };" % ", ".join("{%d,%d}" % b for b in SPIKE_BLOCKS))
    L.append("const uint16_t ks_spike_block_count = %d;" % len(SPIKE_BLOCKS))
    L.append("")
    L.append("const ks_cue_t ks_cues[] = {")
    for t, dur, kind, level, a, b in CUES:
        L.append("    { %d, %d, %d, %d, %d, %d }," % (t, dur, kind, level, a, b))
    L.append("};")
    L.append("const uint16_t ks_cue_count = %d;" % len(CUES))
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")

if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    run_checks()
    wetdry_check(here)
    build_script()
    SPIKE_ACTS = build_spike()
    print("actions %d, cues %d, steps %d of 128" % (len(ACTS), len(CUES), NSTEPS))
    if "--check" not in sys.argv:
        emit(os.path.join(here, "..", "src", "demo", "knock", "knock_data.c"), os.path.join(here, "..", "src", "core", "al_dsp_data.c"))
        print("wrote src/demo/knock/knock_data.c and src/core/al_dsp_data.c")
