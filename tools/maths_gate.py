"""Maths gate: src/ does its maths through SH4ZAM, Kosmaths, or ARM7fold only. Fails on libm, <math.h>, maths #ifdef stand-ins and hand
clamp / min / max / abs / lerp / dot patterns that have an shz_ or ksma_ equivalent. A site that must stay is listed in tools/maths_gate_exceptions.txt
as  path:line-text | reason  (matched on the line's text, not its number, so an edit elsewhere does not break it).
Also fails on comments in src/ and tools/ that say who wanted a change instead of what the code does (rule "comment words").

  python tools/maths_gate.py          exit 0 = clean, 1 = hits (printed as path:line: rule: code)
  python tools/maths_gate.py --maths-only   the maths rules only, without "comment words"
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
EXC = os.path.join(ROOT, "tools", "maths_gate_exceptions.txt")
GENERATED = {"level_data.c", "al_rooms_data.c", "al_dsp_data.c", "knock_data.c", "gun_data.c"}

LIBM = r"sqrtf?|sinf?|cosf?|tanf?|asinf?|acosf?|atanf?|atan2f?|fabsf?|fmaf?|floorf?|ceilf?|roundf?|truncf?|powf?|expf?|exp2f?|logf?|log2f?|log10f?|fminf?|fmaxf?|fmodf?|hypotf?"
RULES = [
    ("libm", re.compile(r"(?<![\w.>])(" + LIBM + r")\s*\(")),
    ("math.h", re.compile(r"#\s*include\s*<math\.h>")),
    ("maths #ifdef", re.compile(r"#\s*if(n?def)?\s*.*\b(GM_HOST)\b")),
    ("hand clamp", re.compile(r"(\w+)\s*<\s*([\w.]+)\s*\?\s*\2\s*:\s*\1\s*>\s*([\w.]+)\s*\?\s*\3\s*:\s*\1")),
    ("hand min/max", re.compile(r"\b(\w+)\s*([<>])=?\s*(\w+)\s*\?\s*\1\s*:\s*\3\b|\b(\w+)\s*([<>])=?\s*(\w+)\s*\?\s*\6\s*:\s*\4\b")),
    ("hand abs", re.compile(r"\b(\w+)\s*<\s*0(\.0f?)?\s*\?\s*-\s*\1\s*:\s*\1\b")),
    ("hand lerp", re.compile(r"\b(\w+)\s*\+\s*\(\s*(\w+)\s*-\s*\1\s*\)\s*\*")),
    ("hand length", re.compile(r"\b([\w>.-]+)\s*\*\s*\1\s*\+\s*([\w>.-]+)\s*\*\s*\2\b")),
    ("hand dot", re.compile(r"\b(\w+)\.x\s*\*\s*(\w+)\.x\s*\+\s*\1\.y\s*\*\s*\2\.y|\b(\w+)\[0\]\s*\*\s*(\w+)\[0\]\s*\+\s*\3\[1\]\s*\*\s*\4\[1\]")),
]
FLOAT_HINT = re.compile(r"\d\.\d*f?\b|\bfloat\b|\d\.f\b")
TOOLS = os.path.join(ROOT, "tools")
COMMENT_WORDS = re.compile(r"\b(owners?|ordered|asked|requested|approved|decided|permission|permitted|sessions?|agents?"
                           r"|lead|junior|senior|parity|cortana|gouache|scholar|planner|designer)\b", re.I)
SCRIPT_EXT = (".py", ".cfg", ".ps1", ".sh")
DOC_QUOTES = ('"""', "'''")

def strip_comments(code, in_comment):
    """Drop /* */ and // comments; in_comment carries a block comment across lines."""
    out, i = "", 0
    while i < len(code):
        if in_comment:
            j = code.find("*/", i)
            if j < 0:
                return out, True
            in_comment, i = False, j + 2
        elif code.startswith("/*", i):
            in_comment, i = True, i + 2
        elif code.startswith("//", i):
            break
        else:
            out += code[i]
            i += 1
    return out, in_comment

def c_comments(line, in_comment):
    """The comment text of one C line; in_comment carries a block comment across lines."""
    out, i = "", 0
    while i < len(line):
        if in_comment:
            j = line.find("*/", i)
            if j < 0:
                return out + line[i:], True
            out += line[i:j]
            in_comment, i = False, j + 2
        elif line.startswith("/*", i):
            in_comment, i = True, i + 2
        elif line.startswith("//", i):
            return out + line[i + 2:], False
        else:
            i += 1
    return out, in_comment

def script_comments(line, in_doc):
    """The comment text of one script line (# comments, Python triple-quoted docstrings); in_doc carries a docstring across lines."""
    quotes = sum(line.count(q) for q in DOC_QUOTES)
    if in_doc or line.lstrip().startswith(DOC_QUOTES):
        return line, in_doc != (quotes % 2 == 1)
    code = re.sub(r'"(\\.|[^"\\])*"' + r"|'(\\.|[^'\\])*'", '""', line)   # a # inside a string is not a comment
    k = code.find("#")
    return (code[k + 1:] if k >= 0 else ""), False

def comment_word_hits(ex, used):
    """Lines in src/ and tools/ whose comments name who wanted a change (COMMENT_WORDS)."""
    hits = []
    for top in (SRC, TOOLS):
        for dp, _, fs in os.walk(top):
            for f in sorted(fs):
                is_c = f.endswith((".c", ".h"))
                if not (is_c or f.endswith(SCRIPT_EXT)) or f in GENERATED:
                    continue
                p = os.path.join(dp, f); rel = os.path.relpath(p, ROOT).replace("\\", "/")
                state = False
                for n, line in enumerate(open(p, encoding="utf-8", errors="replace"), 1):
                    text, state = c_comments(line, state) if is_c else script_comments(line, state)
                    m = COMMENT_WORDS.search(text)
                    if not m:
                        continue
                    k = next((i for i, (ep, et, _) in enumerate(ex) if ep == rel and et and et in line), None)
                    if k is not None:
                        used.add(k); continue
                    hits.append("%s:%d: comment words (%s): %s" % (rel, n, m.group(0), line.strip()[:160]))
    return hits

def exceptions():
    ex = []
    if os.path.exists(EXC):
        for line in open(EXC, encoding="utf-8"):
            line = line.rstrip("\n")
            if line.strip() and not line.startswith("#") and "|" in line:
                where, reason = line.split("|", 1)
                path, _, text = where.strip().partition(":")
                ex.append((path.strip(), text.strip(), reason.strip()))
    return ex

def main():
    ex, hits, used = exceptions(), [], set()
    for dp, _, fs in os.walk(SRC):
        for f in sorted(fs):
            if not f.endswith((".c", ".h")) or f in GENERATED:
                continue
            p = os.path.join(dp, f); rel = os.path.relpath(p, ROOT).replace("\\", "/")
            in_comment = False
            for n, line in enumerate(open(p, encoding="utf-8"), 1):
                code = re.sub(r'"(\\.|[^"\\])*"', '""', line)          # string contents are not code
                code, in_comment = strip_comments(code, in_comment)
                for name, rx in RULES:
                    m = rx.search(code)
                    if not m:
                        continue
                    if name in ("hand clamp", "hand min/max", "hand abs") and not FLOAT_HINT.search(m.group(0)):
                        continue                                       # integer clamps (TL, indices) are not float maths
                    k = next((i for i, (ep, et, _) in enumerate(ex) if ep == rel and et and et in line), None)
                    if k is not None:
                        used.add(k); continue
                    hits.append("%s:%d: %s: %s" % (rel, n, name, line.strip()))
    if "--maths-only" not in sys.argv[1:]:
        hits += comment_word_hits(ex, used)
    for h in hits:
        print(h)
    maths_only = "--maths-only" in sys.argv[1:]
    stale = [ex[i] for i in range(len(ex)) if i not in used and not (maths_only and ex[i][2].startswith("comment words"))]
    for ep, et, _ in stale:
        print("stale exception (no longer matches): %s: %s" % (ep, et))
    print("maths gate: %d hit(s), %d exception(s) used, %d stale" % (len(hits), len(used), len(stale)))
    return 1 if hits or stale else 0

if __name__ == "__main__":
    sys.exit(main())
