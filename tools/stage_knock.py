#!/usr/bin/env python3
"""Stage the two sample files of the Knock demo on the disc root: KNOCK.PCM and DOOR.PCM, raw PCM16 mono 22050 Hz little-endian.

  python tools/stage_knock.py OUT_DIR [--replace]       OUT_DIR is the disc staging folder (build/disc)

Both are our own synthesis (tools/sampletool.py gen knock / gen door), peak -18 dBFS, deterministic, no library audio, no disc audio, no path
from the config. KNOCK.PCM = knock E (shape 1, 0.3 s). DOOR.PCM = the door thunk only (SWELL 0, 0.3 s, the design pick).
Prints the file sizes once. Never plays anything. A file that already exists with different content is left alone unless --replace is given.
Needs numpy only (call it as plain python, not python -I).
"""
import contextlib, io, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sampletool as st

RATE = 22050
EXPECT_BYTES = 13230          # 6615 samples; the engine rounds the sound RAM block up to 32 B: 13,248 B
EXPECT_ALLOC = 13248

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

def main(argv):
    if len(argv) not in (2, 3) or (len(argv) == 3 and argv[2] != "--replace"):
        sys.exit(__doc__)
    out, replace = argv[1], len(argv) == 3
    os.makedirs(out, exist_ok=True)
    files = (("KNOCK.PCM", synth(st.gen_knock, -18.0, 1)), ("DOOR.PCM", synth(st.gen_door, -18.0, 0)))
    bad = 0
    for name, data in files:
        path = os.path.join(out, name)
        alloc = (len(data) + 31) & ~31
        ok = len(data) == EXPECT_BYTES and alloc == EXPECT_ALLOC
        bad += not ok
        if os.path.exists(path) and open(path, "rb").read() != data and not replace:
            print("%s: exists with different content, left alone (pass --replace to overwrite)" % name)
            bad += 1
            continue
        with open(path, "wb") as f:
            f.write(data)
        print("%s: %d bytes (%d samples, sound RAM block %d B), expected %d: %s" % (name, len(data), len(data) // 2, alloc, EXPECT_BYTES, "match" if ok else "MISMATCH"))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main(sys.argv))
