#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 whxpop
# SPDX-License-Identifier: Apache-2.0
"""Compares the C++ compiler with tools/pc2.py:  test_against_reference.py PC2CC [COUNT] [SEED]

Both must give the same diagnostics (code and line) and the same bytes for every
example and for COUNT random files. Also checks that saving a file changes nothing."""
import concurrent.futures
import os
import pathlib
import random
import re
import subprocess
import sys
import tempfile
import unicodedata

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import pc2  # noqa: E402

WORDS = ["a", "word", "字幕字幕", "incomprehensible", "e\u0301", "e\u0323\u0302\u0307", "한국어", "\u1112\u1161\u11ab",
         "👩\u200d🚀", "\u212b", "x" * 60, "字" * 33, "Mr\u00a0Smith", r"\n", r" \n ", r"\\", "|", "\t", "  ", "#no",
         "[", "]", "♪", "नमस्ते", "\u0344", "ﬁ", "\ufb1d", "\U0001d15e"]
WHO = ["Ann", "Bob", "Cy", "Porter 1", "Porter 2", "Zoë", "@sfx", "@music"]


def rare(rng, n=40):
    return rng.randrange(n) == 0


def make(rng):
    out = [rng.choice(["PC2 1.0"] * 40 + ["PC2 1.7  ", "PC2 2.0", "\ufeffPC2 1.0", "WEBVTT"])]
    if not rare(rng, 80):
        out.append("[metadata]")
    out += ["# note", "language: " + rng.choice(["en-GB"] * 30 + ["e", "zh-Hant-TW"])] if not rare(rng, 80) else []
    if rng.random() < .5:
        out.append("aspect: " + rng.choice(["16:9", "4:3", "9:16", "21:9", "1:1", "37:20", "4:1", "1:4", "5:1", "x"]
                                           if rare(rng, 4) else ["16:9", "4:3", "9:16", "21:9", "1:1"]))
    if rng.random() < .5:
        out.append("palette: " + rng.choice(["white, cyan", "white,yellow , #00ff00", "blue", "#101010,pink"]
                                            + (["white,white", "a"] if rare(rng, 4) else [])))
    for extra in ("title: A: b", "x-code: 1", "studio: x", "title: again", "season:", "bad line", "  colour: red"):
        if rare(rng, 12 if extra[0] in "tx" else 60):
            out.append(extra)
    for name in rng.sample(["Ann", "Bob", "Cy", "Dee|", "Ann"], rng.randint(0, 3)):
        if "|" in name and not rare(rng, 5):
            continue
        out.append("character " + name)
        if not rare(rng):
            out.append(f"  {rng.choice(['colour', 'color'])}: " + rng.choice(
                ["white", "yellow", "cyan", "#00008b", "#ff9ecf"] + (["red"] if rare(rng, 5) else [])))
        if rng.random() < .3:
            out += ["  # c", "\tactor : Some One", "  x-id:9"]
    if rng.random() < .6:
        p = lambda lo, hi: rng.choice([f"{rng.randint(lo, hi)}%", f"{rng.randint(lo, hi)}.{rng.randint(0, 99)}%"])
        out += ["region " + rng.choice(["odd"] * 9 + ["bottom", "Odd"]), f"  x: {p(0, 48)}", f"  y: {p(0, 60)}",
                f"  width: {p(10, 62)}", f"  height: {p(6, 39)}"]
        if rng.random() < .7:
            out += ["  align: " + rng.choice(["left", "center", "centre", "right"]),
                    "  anchor: " + rng.choice(["top", "middle", "bottom"])]
    if not rare(rng, 80):
        out.append("[subtitles]")
    t = 0
    stamp = lambda s: f"{s // 3600:02}:{s // 60 % 60:02}:{s % 60:02}.{rng.choice(['000', '000', '500'])}"
    for number in range(rng.randint(1, 3)):
        out.append(rng.choice(["scene", f"scene  Place {number} ", "scene Zoe\u0308"]))
        for who in rng.sample(WHO[:7], rng.randint(0, 2) if rng.random() < .3 else 0):
            if who[0] != "@" or rare(rng, 6):
                out.append(f"colour {who}: " + rng.choice(["green", "white", "#123456", "yellow"]))
        end = t
        for _ in range(rng.randint(0, 7)):
            t += rng.randint(0, 2)
            stop = t + rng.randint(0 if rare(rng, 20) else 1, 6)
            end = max(end, stop + 1)
            text = rng.choice([" ", " ", "", "\t"]).join(
                rng.choice(WORDS[:6] if rng.random() < .8 else WORDS) for _ in range(rng.randint(1, 14)))
            region = rng.choice(list(pc2.DEFAULT_REGIONS) + ["odd"])
            out.append(f"{stamp(t)} --> {stamp(stop)} |{rng.choice(WHO)} | {region}|{text}")
            if rare(rng, 60):
                t = max(0, t - 2)
        t = end
    for bad in ("colour Ann: blue", "nonsense", "00:00:01.000 --> 00:00:02.000 | @x | top | hi", "00:0", "a\x07b"):
        if rare(rng, 60):
            out.insert(rng.randrange(1, len(out)), bad)
    return rng.choice(["\n", "\r\n"]).join(out).encode()


def main():
    tool = str(pathlib.Path(sys.argv[1]).resolve())
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 400
    rng = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    sources = [f.read_bytes() for f in sorted((ROOT / "examples").glob("*.pc2"))]
    sources += [b"", b"\xff", b"\xef\xbb\xbf", b"PC2 1.0\n[metadata]\nlanguage: \xed\xa0\x80\n"]
    sources += [make(rng) for _ in range(count)]

    def run(folder, mode, source, *out):
        path = os.path.join(folder, "in.pc2")
        with open(path, "wb") as f:
            f.write(source)
        p = subprocess.run([tool, mode, path, *out], capture_output=True)
        codes = [(int(a), b) for a, b in re.findall(r"in\.pc2:(\d+): \w+ (\w\d+):", p.stderr.decode())]
        return p, codes

    def check(source):
        """Returns (problem or None, compiled?, codes)."""
        want, report = pc2.compile_source(source)
        codes = sorted((line, code) for line, code, _ in report.items)
        with tempfile.TemporaryDirectory() as folder:
            out = os.path.join(folder, "out.pc2c")
            _, got_codes = run(folder, "compile", source, out)
            got = open(out, "rb").read() if os.path.exists(out) else None
            if sorted(got_codes) != codes:
                return f"diagnostics differ: want {codes}, got {got_codes}", False, codes
            if got != want:
                return "compiled bytes differ", False, codes
            if want is not None:
                saved = run(folder, "format", source)[0].stdout
                again, _ = pc2.compile_source(saved)
                if again != want:
                    return "saving changed the file:\n" + saved.decode(), True, codes
        return None, want is not None, codes

    compiled, seen = 0, set()
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        for source, (problem, ok, codes) in zip(sources, pool.map(check, sources)):
            if problem:
                sys.exit(f"{problem}\n---- source ----\n{source.decode(errors='replace')}")
            compiled += ok
            seen.update(c for _, c in codes)
    missing = {"E001", "E002", "E003", "E004", "E005", "E006", "E007", "E101", "E102", "E103", "E104", "E105"} - seen
    print(f"{len(sources)} files agree, {compiled} compiled; codes seen: {' '.join(sorted(seen))}")
    if count >= 400 and (missing or compiled < count // 5):
        sys.exit(f"the random files are not varied enough: missing {missing}")


if __name__ == "__main__":
    if unicodedata.unidata_version.split(".")[0] < "15":
        print("note: this Python has older Unicode data than the compiler")
    main()
