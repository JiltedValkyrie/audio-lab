#!/usr/bin/env python3
"""Stage the sample files on the disc root: KNOCK.PCM and DOOR.PCM (knock demo) plus the game clips STEP_C1..3, STEP_S1..3, SHOT, HIT (library picks only, an unpicked clip is left off), raw PCM16 mono 22050 Hz little-endian.

  python tools/stage_knock.py OUT_DIR [--replace]       OUT_DIR is the disc staging folder (build/disc)

Source per file, printed once: LIBRARY when SFX_DIR is set in config/config.local and the file named in tools/knock_picks.cfg exists (cut, mono average,
resample, 5 ms / 20 ms edge fades as listed, no gain, no EQ; a path 'archive.zip!member.wav' reads the member from the zip), otherwise SYNTHETIC (our own synthesis, tools/sampletool.py gen knock / gen door,
peak -18 dBFS: knock E and the door thunk). Library audio is only written to the staging folder, never to git.
Checks every file against the engine limit (65,534 samples). Never plays anything. A file that already exists with different content is left
alone unless --replace is given. Needs numpy only (call it as plain python, not python -I).
"""
import contextlib, io, os, shutil, subprocess, sys, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import sampletool as st
import cfg as cfgmod

RATE = 22050
BED_RATE = 11025
BED_CLIPS = ("BED_HALL.PCM", "BED_CORR.PCM", "BED_SMALL.PCM", "BED_WIND.PCM", "BED_RAIN.PCM")   # ambient loops: whole file is the loop, seam crossfade baked here, no edge fade in the engine
GAME_CLIPS = BED_CLIPS + ("STEP_C1.PCM", "STEP_C2.PCM", "STEP_C3.PCM", "STEP_S1.PCM", "STEP_S2.PCM", "STEP_S3.PCM", "SHOT.PCM", "HIT.PCM", "PING.PCM", "BLAST.PCM", "SPLASH.PCM", "THUNDER.PCM", "MAG_OUT.PCM", "MAG_IN.PCM", "SLIDE.PCM")   # game disc: library picks only, never synthetic
CLIP_RATE = {"THUNDER.PCM": 11025}   # one-shots not at RATE: a 5 s thunder roll only fits the sample limit at 11025 Hz
SMP_MARGIN = 64                 # src/core/al_pool.c: zero bytes after a one-shot's last sample (beds have none)
MAX_SAMPLES = 65534           # knock.c limit per file
LOAD_GAIN = {"STEP_C1.PCM": 2, "STEP_C2.PCM": 2, "STEP_C3.PCM": 2, "STEP_S1.PCM": 2, "STEP_S2.PCM": 2, "STEP_S3.PCM": 2, "SPLASH.PCM": 2, "BED_WIND.PCM": 4, "BED_RAIN.PCM": 4}   # src/demo/walk/walk_audio.c STEP_GAIN, SPLASH_GAIN, OUT_GAIN: the engine scales these at load
PICKS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "knock_picks.cfg")

def picks():
    """name -> pick. Lines 'FILE:ID | path | ...' are candidates; 'select FILE ID' chooses one (the last select wins); a plain 'FILE | path | ...' line is an ID-less pick."""
    cand, sel, out = {}, {}, {}
    for line in open(PICKS, encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("select "):
            _, f, i = line.split()
            sel[f] = i
            continue
        f = [c.strip() for c in line.split("|")]
        cand[f[0]] = (f[1], float(f[2]), float(f[3]), float(f[4]), float(f[5]))
    for name in ("KNOCK.PCM", "DOOR.PCM") + GAME_CLIPS:
        key = name + ":" + sel[name] if name in sel else name
        if key in cand:
            out[name] = cand[key] + (sel.get(name, ""),)
    return out

def lib_path(base, rel):
    """Library file of rel under base: a plain path, or 'archive.zip!member' (the zip must exist). None when it is missing."""
    arc, _, member = rel.partition("!")
    path = os.path.join(base, *arc.split("/"))
    if not os.path.isfile(path):
        return None
    return path + "!" + member if member else path

def read_any(path):
    """WAV through sampletool (a zip member 'archive.zip!member.wav' read in memory); MP3 decoded by ffmpeg (a pipe, no temp file),
    channels averaged. Returns float mono and the rate."""
    if "!" in path:
        arc, _, member = path.partition("!")
        with zipfile.ZipFile(arc) as z:
            return st.read_wav_mix(io.BytesIO(z.read(member)))
    if not path.lower().endswith(".mp3"):
        return st.read_wav_mix(path)
    ff = shutil.which("ffmpeg")
    if not ff:
        raise SystemExit("ffmpeg not found: needed to decode " + os.path.basename(path))
    raw = subprocess.run([ff, "-hide_banner", "-loglevel", "error", "-i", path, "-f", "f32le", "-ac", "2", "-"], capture_output=True, check=True).stdout
    a = np.frombuffer(raw, "<f4").reshape(-1, 2).astype(np.float64) * 32768.0
    r = 44100
    return a.mean(axis=1), r

def library(sfx_dir, pick, rate=RATE):
    """Cut from the library file: mono average, fades on the cut, FFT resample to RATE, PCM16. No gain, no EQ. Returns (bytes, note) or None if missing."""
    rel, start, length, fin, fout, pid = pick
    if rel.startswith("GUN_DIR/"):                      # the gun pack lives outside SFX_DIR: config key GUN_DIR (or the environment), never a path in git
        base = os.environ.get("GUN_DIR") or cfgmod.load().get("GUN_DIR", "")
        rel = rel[len("GUN_DIR/"):]
        if not base:
            return None
    else:
        base = sfx_dir
    path = lib_path(base, rel)
    if not path:
        return None
    x, r = read_any(path)
    a = int(round(start * r)); n = int(round(length * r))
    seg = x[a:a + n].copy()
    ni, no = int(round(fin * r / 1000)), int(round(fout * r / 1000))
    if ni: seg[:ni] *= np.hanning(2 * ni)[:ni]
    if no: seg[-no:] *= np.hanning(2 * no)[no:]
    y = seg if r == rate else st.resample(seg, r, rate)
    pcm = st.to_int16(y)
    pk = 20 * np.log10(max(abs(pcm).max(), 1) / 32768.0)
    return pcm.astype("<i2").tobytes(), "%s%s, %d Hz source, %.3f s from %.3f s, fades %g/%g ms, peak %.1f dBFS" % ((pid + " " if pid else "") , rel.split("/")[-1], r, length, start, fin, fout, pk)

def bed(sfx_dir, pick):
    """Ambient loop. pick = (path, start s, length s, seam crossfade ms, rate Hz or 0 = BED_RATE). Mono average, FFT resample to the rate, exactly
    length x rate samples.
    Loop-continuous seam by construction: the file is seg[0:N] where the first X samples are an equal-power blend of seg[i] (rising) and seg[N+i] (falling);
    the last sample seg[N-1] is then followed by the first sample, which is seg[N]: the wave runs on without a step. No edge fades (they would dip the loop point).
    Base wave otherwise as is, no gain, no EQ. Returns (bytes, note) or None if the file is missing."""
    rel, start, length, xf_ms = pick[:4]
    rate = int(pick[4]) or BED_RATE
    path = lib_path(sfx_dir, rel)
    if not path:
        return None
    x, r = read_any(path)
    n = int(round(length * rate)); xs = int(round(xf_ms * rate / 1000.0)); m = int(round(0.2 * rate))   # margin each side keeps the FFT resample wrap off the cut
    need = m + n + xs + m
    a = int(round((start - 0.2) * r)); ln = int(round(need * r / rate))
    if a < 0 or a + ln > len(x):
        raise SystemExit("%s: the cut %.3f s + %.3f s + seam is longer than the file" % (os.path.basename(path), start, length))
    y = st.resample(x[a:a + ln].copy(), r, rate) if r != rate else x[a:a + ln].copy()
    seg = y[m:m + n + xs]
    w = (np.arange(xs) + 0.5) / xs
    out = seg[:n].copy()
    out[:xs] = seg[:xs] * np.sin(w * np.pi / 2) + seg[n:n + xs] * np.cos(w * np.pi / 2)
    pcm = st.to_int16(out)
    pk = 20 * np.log10(max(abs(pcm).max(), 1) / 32768.0)
    return pcm.astype("<i2").tobytes(), "%s, %d Hz source, %.3f s from %.3f s at %d Hz, %g ms equal-power seam, peak %.1f dBFS" % (os.path.basename(path), r, length, start, rate, xf_ms, pk)

def synth(fn, *args):
    got = []
    real = st.write_wav
    st.write_wav = lambda path, pcm, rate: got.append((st.np.asarray(pcm, dtype="<i2"), rate))
    try:
        with contextlib.redirect_stdout(io.StringIO()):
            fn("-", RATE, *args)
    finally:
        st.write_wav = real
    pcm, rate = got[0]
    assert rate == RATE
    return pcm.tobytes()

def gain_over(data, gain):
    """Samples of PCM16 data that pass the int16 range once scaled by gain (al_pcm_gain holds them at full scale)."""
    a = np.frombuffer(data, "<i2").astype(np.int32) * gain
    return int(((a > 32767) | (a < -32768)).sum())


def main(argv):
    if len(argv) not in (2, 3) or (len(argv) == 3 and argv[2] != "--replace"):
        sys.exit(__doc__)
    out, replace = argv[1], len(argv) == 3
    os.makedirs(out, exist_ok=True)
    cfg = cfgmod.load()
    sfx = cfg.get("SFX_DIR", "")
    pk = picks()
    synth_bytes = {"KNOCK.PCM": lambda: synth(st.gen_knock, -18.0, 1), "DOOR.PCM": lambda: synth(st.gen_door, -18.0, 0)}
    bad = 0
    for name in GAME_CLIPS:      # rule: no tones, sweeps or noise on the disc. No pick or no library file = the clip is left off, the event is silent
        if name in BED_CLIPS:
            lib = bed(sfx, pk[name]) if sfx and name in pk else None
        else:
            lib = library(sfx, pk[name], CLIP_RATE.get(name, RATE)) if name in pk and (sfx or pk[name][0].startswith("GUN_DIR/")) else None
        path = os.path.join(out, name)
        if not lib:
            print("%s: OPEN (no pick or library file missing): not staged, that event is silent" % name)
            continue
        data, note = lib
        n = len(data) // 2
        ok = 0 < n <= MAX_SAMPLES
        bad += not ok
        over = gain_over(data, LOAD_GAIN.get(name, 1))
        if over:
            print("%s: %d samples pass int16 after the engine's load gain x%d: FAIL" % (name, over, LOAD_GAIN[name])); bad += 1
        if os.path.exists(path) and open(path, "rb").read() != data and not replace:
            print("%s: exists with different content, left alone (pass --replace to overwrite); would be LIBRARY %s" % (name, note)); bad += 1; continue
        open(path, "wb").write(data)
        print("%s: LIBRARY %s: %d bytes (%d samples, sound RAM block %d B), limit %d samples: %s" % (name, note, len(data), n, (len(data) + (0 if name in BED_CLIPS else SMP_MARGIN) + 31) & ~31, MAX_SAMPLES, "ok" if ok else "TOO LONG"))
    for name in ("KNOCK.PCM", "DOOR.PCM"):
        lib = library(sfx, pk[name]) if sfx and name in pk else None
        if lib:
            data, note = lib; src = "LIBRARY " + note
        else:
            data = synth_bytes[name](); src = "SYNTHETIC (%s)" % ("SFX_DIR unset" if not sfx else "library file missing")
        path = os.path.join(out, name)
        n = len(data) // 2
        ok = 0 < n <= MAX_SAMPLES
        bad += not ok
        if os.path.exists(path) and open(path, "rb").read() != data and not replace:
            print("%s: exists with different content, left alone (pass --replace to overwrite); would be %s" % (name, src))
            bad += 1
            continue
        with open(path, "wb") as f:
            f.write(data)
        print("%s: %s: %d bytes (%d samples, sound RAM block %d B), limit %d samples: %s" % (name, src, len(data), n, (len(data) + 31) & ~31, MAX_SAMPLES, "ok" if ok else "TOO LONG"))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main(sys.argv))
