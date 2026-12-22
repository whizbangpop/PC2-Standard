# SPDX-FileCopyrightText: 2026 whizbangpop
# SPDX-License-Identifier: Apache-2.0
import pathlib
import random
import re
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import pc2  # noqa: E402

META = "PC2 1.0\n[metadata]\nlanguage: en\n"


def run(source):
    out, report = pc2.compile_source(source.encode())
    return out and pc2.decode(out), report.codes


def cues(*lines, meta="", scene="scene\n"):
    return META + meta + "[subtitles]\n" + scene + "\n".join(lines)


def cue(start, stop, who="A", region="bottom", text="Hello"):
    return f"00:00:{start:02}.000 --> 00:00:{stop:02}.000 | {who} | {region} | {text}"


def overlaps(doc):
    for scene in doc["scenes"]:
        for i, a in enumerate(scene["cues"]):
            for b in scene["cues"][:i]:
                if a["start"] < b["stop"] and b["start"] < a["stop"] and pc2.intersects(a["box"], b["box"]):
                    return True
    return False


class Examples(unittest.TestCase):
    EXPECTED = {
        "01-minimal": [], "02-overlapping-speech": [], "03-temporary-colours": ["W201"],
        "04-custom-regions": [],
        "05-warnings": ["W001", "W101", "W102", "W103", "W201", "W203", "W204",
                        "W301", "W302", "W303", "W304", "W305"],
    }

    def test_examples(self):
        files = sorted((ROOT / "examples").glob("*.pc2"))
        self.assertEqual([f.stem for f in files], sorted(self.EXPECTED))
        for f in files:
            with self.subTest(f.name):
                out, report = pc2.compile_source(f.read_bytes())
                self.assertEqual(sorted(report.codes), self.EXPECTED[f.stem])
                self.assertEqual(out, (ROOT / "examples/compiled" / (f.name + "c")).read_bytes())
                self.assertFalse(overlaps(pc2.decode(out)))

    def test_spec_example_and_codes(self):
        spec = (ROOT / "SPEC.md").read_text(encoding="utf-8")
        doc, codes = run(re.search(r"```pc2\n(.*?)```", spec, re.S)[1])
        self.assertEqual(codes, [])
        tool = (ROOT / "tools/pc2.py").read_text(encoding="utf-8")
        self.assertEqual(set(re.findall(r'"([EW]\d{3})"', tool)),
                         set(re.findall(r"^\| ([EW]\d{3}) \|", spec, re.M)))


class Errors(unittest.TestCase):
    def test_each_error(self):
        ok = cue(1, 2)
        region = "region r\n x: {}\n y: 40%\n width: {}\n height: 20%\n"
        cases = {
            "E001": "WEBVTT\n",
            "E003": cues("nonsense", ok),
            "E004": META,
            "E005": cues(ok, meta="character A\n"),
            "E006": cues(ok, meta="aspect: wide\n"),
            "E007": cues(ok, meta="title: a\ntitle: b\n"),
            "E101": cues(cue(2, 2)),
            "E102": cues(cue(1, 5), "scene", cue(4, 6)),
            "E103": cues(cue(1, 2, region="middle")),
            "E104": cues(cue(1, 2, text="word " * 200)),
            "E105": cues(ok, meta=region.format("90%", "20%")),
        }
        for code, source in cases.items():
            with self.subTest(code):
                doc, codes = run(source)
                self.assertIsNone(doc)
                self.assertEqual(set(codes), {code})
        self.assertEqual(pc2.compile_source(b"\xff")[1].codes, ["E002"])


class Colours(unittest.TestCase):
    def test_exhausted_palette_shares_oldest(self):
        doc, codes = run(cues(cue(1, 2, "A"), cue(2, 3, "B"), cue(3, 4, "A"), cue(4, 5, "C"),
                              meta="palette: white, cyan\n"))
        self.assertEqual(codes, ["W202"])
        self.assertEqual([c["colour"] for c in doc["scenes"][0]["cues"]],
                         ["#FFFFFF", "#00FFFF", "#FFFFFF", "#00FFFF"])

    def test_unlisted_avoids_key_colours_and_reset(self):
        doc, codes = run(cues(cue(1, 2, "X"), cue(2, 3, "A"), "scene", "colour A: cyan", cue(4, 5, "A"),
                              "scene", cue(6, 7, "A"), meta="character A\n colour: white\n"))
        self.assertEqual(codes, [])
        self.assertEqual([c["colour"] for s in doc["scenes"] for c in s["cues"]],
                         ["#FFFF00", "#FFFFFF", "#00FFFF", "#FFFFFF"])


class Layout(unittest.TestCase):
    def test_touching_in_time_does_not_stack(self):
        doc, _ = run(cues(cue(1, 2), cue(2, 3)))
        a, b = doc["scenes"][0]["cues"]
        self.assertEqual(a["box"], b["box"])

    def test_text_rules(self):
        doc, _ = run(cues(cue(1, 2, text=r"a | b\\n  c\nd")))
        self.assertEqual(doc["scenes"][0]["cues"][0]["lines"], ["a | b\\n c", "d"])

    def test_no_break_space_keeps_words_together(self):
        text = "x" * 20 + " Mr\u00a0Smith"
        doc, _ = run(cues(cue(1, 2, region="left", text=text)))
        self.assertEqual(doc["scenes"][0]["cues"][0]["lines"], ["x" * 20, "Mr\u00a0Smith"])

    def test_random_files_never_overlap(self):
        rng = random.Random(1)
        compiled = 0
        for _ in range(3000):
            lines, t = [], 1
            for _ in range(rng.randint(2, 12)):
                t += rng.randint(0, 2)
                text = " ".join(rng.choice(["a", "word", "字幕字幕", "incomprehensible"])
                                for _ in range(rng.randint(1, 14)))
                lines.append(cue(t, t + rng.randint(1, 6), rng.choice("ABCDEFGHIJ"),
                                 rng.choice(list(pc2.DEFAULT_REGIONS) + ["odd"]), text))
            aspect = rng.choice(["16:9", "4:3", "9:16", "21:9", "1:1"])
            doc, codes = run(cues(*lines, meta=f"aspect: {aspect}\nregion odd\n x: 20.5%\n y: 33%\n"
                                               " width: 55%\n height: 31.25%\n anchor: middle\n"))
            if doc:
                compiled += 1
                self.assertFalse(overlaps(doc))
                for c in doc["scenes"][0]["cues"]:
                    x, y, w, h = doc["regions"][c["region"]]["box"]
                    bx, by, bw, bh = c["box"]
                    self.assertTrue(x <= bx and y <= by and bx + bw <= x + w and by + bh <= y + h)
            else:
                self.assertEqual({c for c in codes if c[0] == "E"}, {"E104"})
        self.assertGreater(compiled, 1000)


class Decoder(unittest.TestCase):
    DATA = (ROOT / "examples/compiled/02-overlapping-speech.pc2c").read_bytes()

    def test_index_points_at_scenes(self):
        doc = pc2.decode(self.DATA)
        self.assertEqual(doc["index"], [(s["offset"], s["start"], s["end"]) for s in doc["scenes"]])

    def test_damaged_files_are_rejected(self):
        for n in range(len(self.DATA)):
            with self.assertRaises(pc2.PC2Error):
                pc2.decode(self.DATA[:n])
        for n in [i for i in range(len(self.DATA)) if i not in (9, 10, 11)]:
            bad = bytearray(self.DATA)
            bad[n] ^= 0x55
            with self.assertRaises(pc2.PC2Error):
                pc2.decode(bytes(bad))


if __name__ == "__main__":
    unittest.main()
