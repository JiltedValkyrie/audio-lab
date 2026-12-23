"""checks.py: the check step that runs before every image build.

Runs the maths gate, the style gate, the gust table check (tools/gust_bake.py --check) and the
host checks (al_pool_check, al_bed_check, al_host_check, al_phys_check, gust_check, barrel_check,
mirror_check, built with the host gcc in
SCRATCH_DIR/checks). Any red check stops the build:
the failing file:line lines are printed, and the exit code is 1.

The style gate is enforced only for the rules in STYLE_ENFORCED (none yet: report mode); its other
rules are printed with a count and do not stop the build. A rule moves into STYLE_ENFORCED once its
hits are cleared.

Use:
    python tools/checks.py          all checks; exit 0 = green, 1 = red
tools/build.ps1 calls it first; build.ps1 -SkipChecks skips it for a dev build.
"""
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cfg as cfgmod  # noqa: E402

ROOT = cfgmod.ROOT
STYLE_ENFORCED = set()
SH4ZAM = ["-Ithird_party/sh4zam/include", "-Ithird_party/kosmaths/include"]
SH4ZAM_SW = ["third_party/sh4zam/source/sw/" + f
             for f in ("shz_xmtrx_sw.c", "shz_matrix_sw.c", "shz_complex_sw.c")]
HOST_CHECKS = [
    ("al_pool_check", ["-Isrc/core", "-Isrc/attenuation", "-Itools"] + SH4ZAM,
     ["tools/al_pool_check.c", "src/core/al_pool.c", "src/core/al_shadow.c",
      "src/demo/walk/al_rooms_data.c", "src/core/al_dsp_data.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_bed_check", ["-Isrc/core", "-Isrc/attenuation", "-Isrc/demo/walk", "-Itools"] + SH4ZAM,
     ["tools/al_bed_check.c", "src/demo/walk/walk_bed.c", "src/core/al_bed.c",
      "src/demo/walk/level_data.c", "src/demo/walk/al_rooms_data.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_host_check", ["-Isrc/core", "-Itools"],
     ["tools/al_host_check.c", "src/core/al_shadow.c", "src/core/al_mbox.c"], ["-lpthread"]),
    ("al_phys_check", ["-Isrc/core", "-Isrc/demo/walk", "-Itools"] + SH4ZAM,
     ["tools/al_phys_check.c", "src/core/al_phys.c", "src/core/al_mbox.c"] + SH4ZAM_SW,
     ["-lpthread", "-lm"]),
    ("gust_check", ["-Isrc/core", "-Isrc/demo/walk"] + SH4ZAM,
     ["tools/gust_check.c", "src/demo/walk/walk_gust.c", "src/demo/walk/gust_data.c"] + SH4ZAM_SW,
     ["-lm"]),
    ("barrel_check", ["-DGAME_BARREL=1", "-Isrc/demo/walk", "-Isrc/core",
                      "-Ithird_party/sh4der-pvr/include"] + SH4ZAM,
     ["tools/barrel_check.c", "src/demo/walk/game_barrel.c", "src/demo/walk/game_mirror.c",
      "src/demo/walk/game_move.c", "src/demo/walk/level_data.c"] + SH4ZAM_SW, ["-lm"]),
    ("wetwall_check", ["-DGAME_WETWALL=1", "-Isrc/demo/walk", "-Isrc/core",
                       "-Ithird_party/sh4der-pvr/include"] + SH4ZAM,
     ["tools/wetwall_check.c", "src/demo/walk/game_wetwall.c", "src/demo/walk/game_view.c",
      "src/demo/walk/game_nmap.c", "src/demo/walk/game_ao.c", "src/demo/walk/game_move.c",
      "src/demo/walk/level_data.c"] + SH4ZAM_SW, ["-lm"]),
    ("mirror_check",["-Isrc/demo/walk", "-Isrc/core", "-Ithird_party/sh4der-pvr/include"] + SH4ZAM,
     ["tools/mirror_check.c", "src/demo/walk/game_mirror.c", "src/demo/walk/game_move.c",
      "src/demo/walk/level_data.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_pl2_test", ["-Isrc/effects"] + SH4ZAM,
     ["tests/al_pl2_test.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_binaural_test", ["-Isrc/effects"] + SH4ZAM,
     ["tests/al_binaural_test.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_env_preset_test", ["-Isrc/effects"] + SH4ZAM,
     ["tests/al_env_preset_test.c"] + SH4ZAM_SW, ["-lm"]),
    ("al_duck_test", ["-Isrc/attenuation"] + SH4ZAM,
     ["tests/al_duck_test.c"] + SH4ZAM_SW, ["-lm"]),
]


def run(cmd, env=None):
    """Runs cmd in the repository root. Returns (exit code, output text)."""
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    return p.returncode, p.stdout + p.stderr


def gate(script):
    """Runs one gate script. Returns its hit lines (path:line: rule: text) and its summary line."""
    _, out = run([sys.executable, "-I", os.path.join("tools", script)])
    lines = [l for l in out.splitlines() if l.strip()]
    summary = lines[-1] if lines else script + ": no output"
    return [l for l in lines[:-1] if l.count(":") >= 3], summary


def host_env(cfg):
    """The gcc to use and an environment whose PATH finds its DLLs. gcc from MSYS2_ROOT/mingw64."""
    env = dict(os.environ)
    msys = cfg.get("MSYS2_ROOT", "")
    bin_dir = os.path.join(msys, "mingw64", "bin") if msys and not msys.startswith("<") else ""
    gcc = os.path.join(bin_dir, "gcc.exe") if bin_dir else ""
    if not gcc or not os.path.exists(gcc):
        gcc = shutil.which("gcc") or ""
    if bin_dir:
        env["PATH"] = bin_dir + os.pathsep + env.get("PATH", "")
    return gcc, env


def host_checks(cfg):
    """Builds and runs each host check. Returns a list of failure lines (empty = all PASS)."""
    scratch = cfgmod.need(cfg, "SCRATCH_DIR")
    if scratch.startswith("<") or not os.path.isabs(scratch):
        return ["SCRATCH_DIR must be an absolute folder (config/config.local), got: " + scratch]
    out_dir = os.path.join(scratch, "checks")
    os.makedirs(out_dir, exist_ok=True)
    gcc, env = host_env(cfg)
    if not gcc:
        return ["no host gcc: set MSYS2_ROOT in config/config.local"]
    fails = []
    for name, incs, srcs, libs in HOST_CHECKS:
        exe = os.path.join(out_dir, name + (".exe" if os.name == "nt" else ""))
        rc, out = run([gcc, "-O2", "-DAL_HOST"] + incs + srcs + ["-o", exe] + libs, env)
        if rc:
            fails.append("%s: build failed" % name)
            fails += ["  " + l for l in out.splitlines() if "error" in l][:10]
            continue
        rc, out = run([exe], env)
        if rc:
            fails.append("%s: FAIL" % name)
            fails += ["  " + l for l in out.splitlines() if "FAIL" in l or "DIFF" in l][:10]
        else:
            print("%s: PASS" % name)
    return fails


def main():
    cfg = cfgmod.load()
    red = []

    hits, summary = gate("maths_gate.py")
    print(summary)
    red += hits

    rc, out = run([sys.executable, "-I", os.path.join("tools", "style_gate.py"), "--self-test"])
    print(out.strip().splitlines()[-1] if out.strip() else "style gate self-test: no output")
    if rc:
        red += [l for l in out.splitlines() if ": FAIL: " in l] or ["style gate self-test failed"]

    hits, summary = gate("style_gate.py")
    enforced = [h for h in hits if h.split(": ")[1] in STYLE_ENFORCED]
    print("%s (enforced: %d, reported only: %d)" % (summary, len(enforced), len(hits) - len(enforced)))
    red += enforced
    for h in hits[:20]:
        print("  style: " + h)

    rc, out = run([sys.executable, "-I", os.path.join("tools", "gust_bake.py"), "--check"])
    print(out.strip() or "gust_bake: no output")
    if rc:
        red += ["gust_data.c differs from a fresh bake: run python tools/gust_bake.py"]

    red += host_checks(cfg)

    if red:
        print("\nCHECKS RED: %d line(s). No image is built." % len(red))
        for l in red:
            print(l)
        return 1
    print("CHECKS GREEN")
    return 0


if __name__ == "__main__":
    sys.exit(main())
