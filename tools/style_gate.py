"""style_gate.py: checks C sources against the project style (KallistiOS / SH4ZAM C style).

Checks the layout rules a script can see: 100 columns, no tabs or trailing blanks, braces on every
if / else / for / while, one statement and one declaration per line, a file header of three parts
(what it is, what it does, how to use it; at most 20 lines), a doc comment before every function,
and comments free of tracker IDs, status words, KB / dBFS figures, question IDs and words naming
who wanted a change. Speculation ("if ... then") and magic numbers are left to review.
Also fails on a port-template placeholder left in src/, tools/, config/ or the Makefile.

Use:
    python tools/style_gate.py                     every .c / .h under src/
    python tools/style_gate.py FILE [FILE ...]     only these files
Exit 0 = clean, 1 = hits (path:line: rule: text). A line that must stay is listed in
tools/style_gate_exceptions.txt (or tools/maths_gate_exceptions.txt) as  path:line-text | reason.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from maths_gate import COMMENT_WORDS, GENERATED, ROOT, c_comments  # noqa: E402

SRC = os.path.join(ROOT, "src")
EXC = [os.path.join(ROOT, "tools", f) for f in ("style_gate_exceptions.txt", "maths_gate_exceptions.txt")]
MAX_COLS = 100
MAX_HEADER_LINES = 20
PLACEHOLDER_DIRS = ("src", "tools", "config")
PLACEHOLDER_FILES = ("Makefile",)
PLACEHOLDER = re.compile(r"<(Game|project|source platform|year|GAME TITLE|VOLUMEID)>")

CONTROL = re.compile(r"^\s*(\}\s*)?(if|else\s+if|for|while|else|do)\b")
TYPE_START = re.compile(r"^\s*(static\s+)?(const\s+)?(unsigned\s+|signed\s+)?"
                        r"(float|double|int|char|short|long|void|uint\d+_t|int\d+_t|size_t|[a-z_]+_t)\b")
BANNED = [
    ("tracker id", re.compile(r"\bF-[A-Z]+-")),
    ("status word", re.compile(r"\b(ESTIMATE|ASSUMPTION|OPEN|REPORTED|DONE|CODED|PARKED|DEPARTURE|RETIRED)\b")),
    ("cost figure", re.compile(r"\b\d[\d,.]*\s*KB\b|\bKB\b")),
    ("dBFS figure", re.compile(r"dBFS")),
    ("question id", re.compile(r"\bQ\d+\b")),
]


def code_only(line, in_comment):
    """The code of one C line: comments and string contents removed."""
    line = re.sub(r'"(\\.|[^"\\])*"', '""', line)
    line = re.sub(r"'(\\.|[^'\\])*'", "''", line)
    out, i = "", 0
    while i < len(line):
        if in_comment:
            j = line.find("*/", i)
            if j < 0:
                return out, True
            in_comment, i = False, j + 2
        elif line.startswith("/*", i):
            in_comment, i = True, i + 2
        elif line.startswith("//", i):
            break
        else:
            out += line[i]
            i += 1
    return out, in_comment


def top_level(code, ch):
    """How many times ch appears outside (), [] and {}."""
    depth, n = 0, 0
    for c in code:
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == ch and depth == 0:
            n += 1
    return n


def header_hits(lines):
    """The file header: a leading comment of at most MAX_HEADER_LINES lines with a name line,
    a description and a 'Use:' part."""
    if not lines or not lines[0].lstrip().startswith("/*"):
        return [(1, "header", "the file does not start with a header comment")]
    end = next((i for i, l in enumerate(lines) if "*/" in l), len(lines) - 1)
    head = lines[:end + 1]
    hits = []
    if len(head) > MAX_HEADER_LINES:
        hits.append((1, "header", "header is %d lines (at most %d)" % (len(head), MAX_HEADER_LINES)))
    if ":" not in head[0]:
        hits.append((1, "header", "first line is not 'name: what it is'"))
    if len(head) < 3:
        hits.append((1, "header", "no description of what it does"))
    if not any(re.match(r"\s*\*?\s*(Use|Usage):", l) for l in head):
        hits.append((1, "header", "no 'Use:' part (entry points, call order)"))
    return hits


def file_hits(path):
    lines = open(path, encoding="utf-8").read().split("\n")
    hits = header_hits(lines)
    in_comment = False
    in_comment_c = False
    prev_line = ""
    for n, line in enumerate(lines, 1):
        prev_code_line = prev_line
        if line.strip():
            prev_line = line
        if len(line) > MAX_COLS:
            hits.append((n, "width", "%d columns" % len(line)))
        if "\t" in line:
            hits.append((n, "tab", "tab character"))
        if line != line.rstrip():
            hits.append((n, "trailing blank", "space at the end of the line"))

        text, in_comment_c = c_comments(line, in_comment_c)
        for name, rx in BANNED:
            m = rx.search(text)
            if m:
                hits.append((n, "comment " + name, m.group(0)))
        m = COMMENT_WORDS.search(text)
        if m:
            hits.append((n, "comment words", m.group(0)))

        code, in_comment = code_only(line, in_comment)
        stripped = code.strip()
        if not stripped or stripped.startswith("#"):
            continue
        is_for = re.match(r"^\s*for\b", code) is not None
        if top_level(code, ";") > (0 if is_for else 1):
            hits.append((n, "one statement a line", stripped[:60]))
        if CONTROL.match(code) and code.count("(") == code.count(")"):
            if not stripped.endswith("{") and not stripped.endswith("while (0);"):
                if not (stripped.startswith("}") and stripped.endswith(";")):
                    hits.append((n, "braces", stripped[:60]))
        if TYPE_START.match(code) and "(" not in code.split("=")[0] and top_level(code, ",") > 0:
            if not stripped.endswith("{") and not stripped.endswith("= {"):
                hits.append((n, "one declaration a line", stripped[:60]))
        if re.match(r"^[a-z_].*\)\s*\{\s*$", code) and not CONTROL.match(code):
            if not prev_code_line.rstrip().endswith("*/"):
                hits.append((n, "function doc", "no doc comment right before " + stripped[:40]))
    return hits


def placeholder_files():
    """Every text file the placeholder rule covers: src/, tools/, config/ and the Makefile."""
    out = [os.path.join(ROOT, f) for f in PLACEHOLDER_FILES]
    for d in PLACEHOLDER_DIRS:
        for dp, dns, fs in os.walk(os.path.join(ROOT, d)):
            dns[:] = [n for n in dns if n not in ("__pycache__", ".git")]
            out += [os.path.join(dp, f) for f in sorted(fs)]
    return [p for p in out if os.path.isfile(p)]


def placeholder_hits(path):
    """Lines of one file that still hold a port-template placeholder."""
    try:
        text = open(path, encoding="utf-8").read()
    except (UnicodeDecodeError, OSError):
        return []
    hits = []
    for n, line in enumerate(text.split("\n"), 1):
        m = PLACEHOLDER.search(line)
        if m:
            hits.append((n, "placeholder", m.group(0)))
    return hits


def exceptions():
    ex = []
    for exc in EXC:
        if not os.path.exists(exc):
            continue
        for line in open(exc, encoding="utf-8"):
            line = line.rstrip("\n")
            if line.strip() and not line.startswith("#") and "|" in line:
                where, reason = line.split("|", 1)
                path, _, text = where.strip().partition(":")
                ex.append((path.strip(), text.strip(), reason.strip()))
    return ex


def main(argv):
    files = [os.path.abspath(a) for a in argv]
    scan = files or placeholder_files()
    if not files:
        for dp, _, fs in os.walk(SRC):
            files += [os.path.join(dp, f) for f in sorted(fs) if f.endswith((".c", ".h")) and f not in GENERATED]
    checks = [(p, file_hits) for p in files if p.endswith((".c", ".h"))]
    checks += [(p, placeholder_hits) for p in scan]
    ex, used, count = exceptions(), set(), 0
    for p, check in checks:
        rel = os.path.relpath(p, ROOT).replace("\\", "/")
        lines = open(p, encoding="utf-8", errors="replace").read().split("\n")
        for n, rule, what in check(p):
            text = lines[n - 1] if n - 1 < len(lines) else ""
            k = next((i for i, (ep, et, _) in enumerate(ex) if ep == rel and et and et in text), None)
            if k is not None:
                used.add(k)
                continue
            print("%s:%d: %s: %s" % (rel, n, rule, what))
            count += 1
    print("style gate: %d hit(s) in %d file(s), %d exception(s) used" % (count, len(files), len(used)))
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
