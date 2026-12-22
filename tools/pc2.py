#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 whizbangpop
# SPDX-License-Identifier: Apache-2.0
"""Reference compiler and decoder for PC2 1.0 (see SPEC.md). Standard library only.

  pc2.py check   FILE.pc2              report errors and warnings
  pc2.py compile FILE.pc2 OUT.pc2c     check, then write the compiled file
  pc2.py dump    FILE.pc2c             decode a compiled file to JSON

Exit status: 0 = no errors (there may be warnings), 1 = errors, 2 = bad usage.
"""
import json
import re
import struct
import sys
import unicodedata
import zlib

SIGNATURE = b"\x89PC2\r\n\x1a\n"
VERSION = (1, 0)
FULL = 10000                      # 100.00 %
SAFE = (500, 500, 9500, 9500)     # x0, y0, x1, y1
COLOURS = {
    "white": "#FFFFFF", "yellow": "#FFFF00", "cyan": "#00FFFF", "green": "#00FF00",
    "orange": "#FFA500", "pink": "#FF9ECF", "blue": "#8AB8FF", "lavender": "#C8A2FF",
}
PALETTE = list(COLOURS.values())
SOUND_COLOUR = "#C0C0C0"
SOUND_KINDS = {"@sfx": 1, "@music": 2}
ALIGNS = ["left", "centre", "right"]
ANCHORS = ["top", "middle", "bottom"]
# name: (x, y, width, height, align, anchor)
DEFAULT_REGIONS = {
    "top-left": (500, 500, 4000, 2000, "left", "top"),
    "top": (1500, 500, 7000, 2000, "centre", "top"),
    "top-right": (5500, 500, 4000, 2000, "right", "top"),
    "left": (500, 3000, 4000, 4000, "left", "middle"),
    "right": (5500, 3000, 4000, 4000, "right", "middle"),
    "bottom-left": (500, 7500, 4000, 2000, "left", "bottom"),
    "bottom": (1500, 7500, 7000, 2000, "centre", "bottom"),
    "bottom-right": (5500, 7500, 4000, 2000, "right", "bottom"),
}
FALLBACK = ["bottom", "top", "bottom-left", "bottom-right",
            "top-left", "top-right", "left", "right"]
FILE_KEYS = {"title", "description", "language", "aspect", "palette", "imdb",
             "season", "episode", "author", "created"}
CHARACTER_KEYS = {"colour", "actor", "description", "imdb"}
REGION_KEYS = {"x", "y", "width", "height", "align", "anchor", "description"}

BLANK = " \t"   # the only characters treated as spaces; a no-break space is text
TIME = r"(\d{2,3}):([0-5]\d):([0-5]\d)\.(\d{3})"
CUE = re.compile(rf"{TIME}[ \t]+-->[ \t]+{TIME}[ \t]*\|([^|]*)\|([^|]*)\|(.*)", re.ASCII)
KEY = re.compile(r"([a-z][a-z0-9-]*)[ \t]*:[ \t]*(.*)")
REGION_NAME = re.compile(r"[a-z][a-z0-9-]*")
PERCENT = re.compile(r"(\d{1,3})(?:\.(\d{1,2}))?%", re.ASCII)


class PC2Error(Exception):
    pass


class Report:
    def __init__(self):
        self.items = []

    def add(self, code, line, message):
        self.items.append((line, code, message))

    @property
    def errors(self):
        return [i for i in self.items if i[1][0] == "E"]

    @property
    def codes(self):
        return [i[1] for i in self.items]

    def lines(self, name):
        for line, code, message in sorted(self.items):
            word = "error" if code[0] == "E" else "warning"
            yield f"{name}:{line}: {word} {code}: {message}"


# ---- helpers -------------------------------------------------------------

def parse_colour(text):
    text = text.strip(BLANK)
    if text in COLOURS:
        return COLOURS[text]
    if re.fullmatch(r"#[0-9A-Fa-f]{6}", text):
        return text.upper()
    return None


def contrast_with_black(colour):
    def linear(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = (linear(int(colour[i:i + 2], 16)) for i in (1, 3, 5))
    return (0.2126 * r + 0.7152 * g + 0.0722 * b + 0.05) / 0.05


def cells(text):
    """Width of text in cells (SPEC 7.2)."""
    n = 0
    for ch in text:
        if unicodedata.category(ch) in ("Mn", "Me", "Cf"):
            continue
        n += 2 if unicodedata.east_asian_width(ch) in "WF" else 1
    return n


def split_word(word, limit):
    parts, current = [], ""
    for ch in word:
        if current and cells(current + ch) > limit:
            parts.append(current)
            current = ""
        current += ch
    return parts + [current]


def wrap(text, limit):
    """Greedy wrap (SPEC 7.3). Returns (lines, whether a word was broken)."""
    lines, broken = [], False
    for paragraph in text.split("\n"):
        current = ""
        for word in paragraph.split(" "):
            if current and cells(current + " " + word) <= limit:
                current += " " + word
                continue
            if current:
                lines.append(current)
            pieces = split_word(word, limit)
            broken |= len(pieces) > 1
            lines += pieces[:-1]
            current = pieces[-1]
        lines.append(current)
    return lines, broken


def unescape(text):
    out, i = "", 0
    while i < len(text):
        if text[i] == "\\":
            nxt = text[i + 1:i + 2]
            if nxt not in ("n", "\\"):
                return None
            out += "\n" if nxt == "n" else "\\"
            i += 2
        else:
            out += text[i]
            i += 1
    return out


def intersects(a, b):
    return (a[0] < b[0] + b[2] and b[0] < a[0] + a[2]
            and a[1] < b[1] + b[3] and b[1] < a[1] + a[3])


# ---- parsing (SPEC 4 to 6) -------------------------------------------------

def parse(data, report):
    doc = {"meta": {}, "characters": {}, "regions": {}, "scenes": [],
           "aspect": (16, 9), "palette": PALETTE}
    try:
        text = data.decode("utf-8-sig")
    except UnicodeDecodeError:
        report.add("E002", 1, "file is not valid UTF-8")
        return doc
    lines = unicodedata.normalize("NFC", text).replace("\r\n", "\n").split("\n")
    header = re.fullmatch(r"PC2 ([0-9]+)\.([0-9]+)", lines[0].rstrip(BLANK))
    if not header or int(header[1]) != VERSION[0]:
        report.add("E001", 1, "first line must be 'PC2 1.0'")
        return doc

    section, block, scene = None, None, None
    raw_regions = []
    for number, raw in enumerate(lines[1:], 2):
        line = raw.strip(BLANK)
        if not line or line.startswith("#"):
            continue
        if (len(line.encode()) > 65535
                or any(unicodedata.category(c) in ("Cc", "Zl", "Zp") and c != "\t" for c in line)):
            report.add("E003", number, "line is too long or contains control characters")
            continue
        if line in ("[metadata]", "[subtitles]"):
            expected = {None: "[metadata]", "[metadata]": "[subtitles]"}.get(section)
            if line != expected:
                report.add("E004", number, f"unexpected section {line}")
            section, block = line, None
            continue
        if section == "[metadata]":
            block = metadata_line(doc, raw_regions, block, raw, line, number, report)
        elif section == "[subtitles]":
            scene = subtitle_line(doc, scene, line, number, report)
        else:
            report.add("E003", number, "content before [metadata]")
    if section != "[subtitles]":
        report.add("E004", len(lines), "file must have [metadata] then [subtitles]")
    finish_metadata(doc, raw_regions, report)
    return doc


def metadata_line(doc, raw_regions, block, raw, line, number, report):
    indented = raw[0] in " \t"
    word, _, name = line.partition(" ")
    if not indented and word in ("character", "region") and not KEY.fullmatch(line.split(" ")[0]):
        name = name.strip(BLANK)
        entry = {"name": name, "line": number, "props": {}, "type": word}
        if word == "character":
            if not name or "|" in name or name.startswith("@"):
                report.add("E006", number, "character name is empty, contains '|' or starts with '@'")
            elif name in doc["characters"]:
                report.add("E007", number, f"character '{name}' is declared twice")
            else:
                doc["characters"][name] = entry
        elif not REGION_NAME.fullmatch(name):
            report.add("E006", number, "region names use a-z, 0-9 and '-', starting with a letter")
        else:
            raw_regions.append(entry)
        return entry
    match = KEY.fullmatch(line)
    if not match:
        report.add("E003", number, "expected 'key: value', 'character NAME' or 'region NAME'")
        return block
    key, value = match.groups()
    if key == "color":
        key = "colour"
    if indented and block is None:
        report.add("E003", number, "indented line does not belong to a character or region")
        return None
    if indented:
        target = block["props"]
        known = CHARACTER_KEYS if block["type"] == "character" else REGION_KEYS
    else:
        target, known, block = doc["meta"], FILE_KEYS, None
    if key in target:
        report.add("E007", number, f"'{key}' is given twice")
    elif not value:
        report.add("E006", number, f"'{key}' is empty")
    elif key not in known and not key.startswith("x-"):
        report.add("W001", number, f"unknown key '{key}' ignored; custom keys start with 'x-'")
    else:
        target[key] = value
        if target is not doc["meta"]:
            block.setdefault("lines", {})[key] = number
        else:
            doc.setdefault("lines", {})[key] = number
    return block


def finish_metadata(doc, raw_regions, report):
    meta, where = doc["meta"], doc.get("lines", {})
    if "language" not in meta:
        report.add("E005", 1, "metadata must give a language")
    elif not re.fullmatch(r"[A-Za-z]{2,8}(-[A-Za-z0-9]{1,8})*", meta["language"]):
        report.add("E006", where["language"], "language must be a BCP 47 tag such as en-GB")
    if "aspect" in meta:
        m = re.fullmatch(r"([1-9][0-9]{0,3}):([1-9][0-9]{0,3})", meta["aspect"])
        ratio = int(m[1]) / int(m[2]) if m else 0
        if 0.25 <= ratio <= 4:
            doc["aspect"] = (int(m[1]), int(m[2]))
        else:
            report.add("E006", where["aspect"], "aspect must be W:H, between 1:4 and 4:1")
    if "palette" in meta:
        palette = [parse_colour(c) for c in meta["palette"].split(",")]
        if None in palette or len(set(palette)) != len(palette):
            report.add("E006", where["palette"], "palette has an invalid or repeated colour")
        else:
            doc["palette"] = palette
            for c in palette:
                check_contrast(c, where["palette"], report)

    seen = {}
    for name, entry in doc["characters"].items():
        entry["colour"] = None
        if "colour" not in entry["props"]:
            report.add("E005", entry["line"], f"character '{name}' has no colour")
            continue
        line = entry["lines"]["colour"]
        colour = parse_colour(entry["props"]["colour"])
        if not colour:
            report.add("E006", line, f"'{entry['props']['colour']}' is not a colour")
            continue
        if colour in seen:
            report.add("W203", line, f"'{name}' has the same colour as '{seen[colour]}'")
        seen.setdefault(colour, name)
        check_contrast(colour, line, report)
        entry["colour"] = colour

    metrics(doc)
    regions = {n: {"box": v[:4], "align": v[4], "anchor": v[5], "default": True}
               for n, v in DEFAULT_REGIONS.items()}
    for entry in raw_regions:
        custom_region(doc, regions, entry, report)
    doc["regions"] = regions
    if len(regions) > 255:
        report.add("E006", 1, "too many regions")


def check_contrast(colour, line, report):
    ratio = contrast_with_black(colour)
    if ratio < 4.5:
        report.add("W204", line, f"{colour} has low contrast on black ({ratio:.1f}:1, needs 4.5:1)")


def metrics(doc):
    w, h = doc["aspect"]
    short = min(w, h)
    doc["line_height"] = -(-540 * short // h)
    doc["cell_width"] = -(-270 * short // w)


def columns(doc, region):
    return region["box"][2] // doc["cell_width"] - 1


def custom_region(doc, regions, entry, report):
    name, props, line = entry["name"], entry["props"], entry["line"]
    if name in DEFAULT_REGIONS:
        report.add("W101", line, f"'{name}' is a default region and cannot be overridden; this definition is ignored")
        return
    if name in regions:
        report.add("E007", line, f"region '{name}' is declared twice")
        return
    box = []
    for key in ("x", "y", "width", "height"):
        if key not in props:
            report.add("E005", line, f"region '{name}' has no {key}")
            continue
        m = PERCENT.fullmatch(props[key])
        if m:
            box.append(int(m[1]) * 100 + int((m[2] or "0").ljust(2, "0")))
        else:
            report.add("E006", entry["lines"][key], f"{key} must be a percentage such as 12.5%")
    align, anchor = props.get("align", "centre"), props.get("anchor", "bottom")
    if align == "center":
        align = "centre"
    if align not in ALIGNS or anchor not in ANCHORS:
        report.add("E006", line, "align is left/centre/right; anchor is top/middle/bottom")
        return
    if len(box) < 4:
        return
    region = {"box": tuple(box), "align": align, "anchor": anchor, "default": False}
    regions[name] = region
    x, y, w, h = box
    if x + w > FULL or y + h > FULL or columns(doc, region) < 2 or h < doc["line_height"]:
        report.add("E105", line, f"region '{name}' is outside the picture or too small for one line")
        return
    if x < SAFE[0] or y < SAFE[1] or x + w > SAFE[2] or y + h > SAFE[3]:
        report.add("W103", line, f"region '{name}' extends outside the safe area")
    for other, spec in DEFAULT_REGIONS.items():
        ox, oy, ow, oh = spec[:4]
        shared = max(0, min(x + w, ox + ow) - max(x, ox)) * max(0, min(y + h, oy + oh) - max(y, oy))
        if shared * 2 >= min(w * h, ow * oh):
            report.add("W102", line, f"region '{name}' covers the same area as default region '{other}'; consider using that instead")


def subtitle_line(doc, scene, line, number, report):
    if line == "scene" or line.startswith("scene "):
        scene = {"name": line[5:].strip(BLANK), "line": number, "cues": [], "colours": {}}
        doc["scenes"].append(scene)
        return scene
    if scene is None:
        report.add("E003", number, "subtitle appears before the first 'scene' line")
        return scene
    if re.match(r"colou?r ", line):
        name, sep, value = line.split(" ", 1)[1].rpartition(":")
        name, colour = name.strip(BLANK), parse_colour(value)
        if not sep or scene["cues"]:
            report.add("E003", number, "write 'colour NAME: COLOUR' before the scene's first subtitle")
        elif not colour or not name or name.startswith("@"):
            report.add("E006", number, "invalid character name or colour")
        elif name in scene["colours"]:
            report.add("E007", number, f"'{name}' already has a colour for this scene")
        else:
            if colour in scene["colours"].values():
                report.add("W203", number, f"{colour} is already set for another character in this scene")
            check_contrast(colour, number, report)
            scene["colours"][name] = colour
        return scene
    m = CUE.fullmatch(line)
    if not m:
        report.add("E003", number, "expected 'START --> STOP | CHARACTER | REGION | TEXT'")
        return scene
    t = [int(v) for v in m.groups()[:8]]
    start, stop = (((a * 60 + b) * 60 + c) * 1000 + d for a, b, c, d in (t[:4], t[4:]))
    speaker, region, text = (v.strip(BLANK) for v in m.groups()[8:])
    text = unescape(text)
    if text is None:
        report.add("E003", number, r"the only escapes are \n and \\")
        return scene
    text = "\n".join(re.sub("[ \t]+", " ", p).strip(BLANK) for p in text.split("\n"))
    if not speaker or (speaker[0] == "@" and speaker not in SOUND_KINDS):
        report.add("E006", number, "character is empty or an unknown '@' name")
    if not all(text.split("\n")):
        report.add("E006", number, "text is empty or has an empty line")
        return scene
    if stop <= start:
        report.add("E101", number, "stop must be later than start")
    if scene["cues"] and start < scene["cues"][-1]["start"]:
        report.add("W304", number, "subtitle is out of time order and has been sorted")
    kind = SOUND_KINDS.get(speaker, 0)
    if kind == 1 and not (text[0] == "[" and text[-1] == "]"):
        text = f"[{text}]"
    if kind == 2 and not (text[0] == "♪" and text[-1] == "♪"):
        text = f"♪ {text} ♪"
    scene["cues"].append({"start": start, "stop": stop, "speaker": speaker, "kind": kind,
                          "region": region, "text": text, "line": number})
    return scene


# ---- resolving (SPEC 7 and 8) ----------------------------------------------

def resolve(doc, report):
    previous_end = 0
    scenes = []
    for scene in doc["scenes"]:
        if not scene["cues"]:
            report.add("W305", scene["line"], "scene has no subtitles and has been dropped")
            continue
        scenes.append(scene)
        scene["cues"].sort(key=lambda c: c["start"])   # stable: ties keep source order
        scene["start"] = scene["cues"][0]["start"]
        scene["end"] = max(c["stop"] for c in scene["cues"])
        if scene["start"] < previous_end:
            report.add("E102", scene["line"], "scene starts before the previous scene has finished")
        previous_end = max(previous_end, scene["end"])
        assign_colours(doc, scene, report)
        place(doc, scene, report)
    doc["scenes"] = scenes


def assign_colours(doc, scene, report):
    characters = doc["characters"]
    declared = {c["colour"] for c in characters.values()}
    assigned = dict(scene["colours"])
    last_used = {colour: -1 for colour in assigned.values()}
    for order, cue in enumerate(scene["cues"]):
        name = cue["speaker"]
        if cue["kind"]:
            cue["colour"] = SOUND_COLOUR
            continue
        if name not in assigned:
            own = characters[name]["colour"] if name in characters else None
            used = set(assigned.values())
            if own and own not in used:
                colour = own
            else:
                free = [c for c in doc["palette"] if c not in used]
                colour = next((c for c in free if c not in declared), free[0] if free else None)
                if colour is None:
                    colour = min(doc["palette"], key=lambda c: last_used.get(c, -1))
                    report.add("W202", cue["line"], f"no unused colours left in this scene; '{name}' shares {colour}")
                if own:
                    report.add("W201", cue["line"], f"{own} is in use, so '{name}' is {colour} until the next scene")
            assigned[name] = colour
        cue["colour"] = assigned[name]
        last_used[cue["colour"]] = order


def fit(doc, name, cue, active):
    """Try to place cue in one region. Returns (box, lines, broken, blockers) or None."""
    region = doc["regions"][name]
    rx, ry, rw, rh = region["box"]
    lines, broken = wrap(cue["text"], columns(doc, region))
    w = (max(map(cells, lines)) + 1) * doc["cell_width"]
    h = len(lines) * doc["line_height"]
    if w > rw or h > rh or len(lines) > 255:
        return None
    x = {"left": rx, "centre": rx + (rw - w) // 2, "right": rx + rw - w}[region["align"]]
    y = {"top": ry, "middle": ry + (rh - h) // 2, "bottom": ry + rh - h}[region["anchor"]]
    blockers = []
    while True:
        box = (x, y, w, h)
        hit = next((c for c in active if intersects(box, c["box"])), None)
        if hit is None:
            return box, lines, broken, blockers
        blockers.append(hit)
        y = hit["box"][1] - h if region["anchor"] == "bottom" else hit["box"][1] + hit["box"][3]
        if y < ry or y + h > ry + rh:
            return None


def place(doc, scene, report):
    placed = []
    for cue in scene["cues"]:
        wanted = cue["region"]
        if wanted not in doc["regions"]:
            report.add("E103", cue["line"], f"unknown region '{wanted}'")
            continue
        if cue["stop"] <= cue["start"]:
            continue
        active = [c for c in placed if c["stop"] > cue["start"]]
        for name in [wanted] + [r for r in FALLBACK if r != wanted]:
            result = fit(doc, name, cue, active)
            if result:
                break
        else:
            report.add("E104", cue["line"], "no region can show this subtitle without overlapping another")
            continue
        cue["box"], cue["lines"], broken, blockers = result
        cue["region"] = name
        if name != wanted:
            report.add("W302", cue["line"], f"no room in '{wanted}'; subtitle moved to '{name}'")
        else:
            for other in blockers:
                if other["region"] != name:
                    report.add("W301", cue["line"], f"would overlap the subtitle on line {other['line']} in '{other['region']}'; shifted clear of it")
                    break
        if broken:
            report.add("W303", cue["line"], "a word is wider than the region and has been split")
        placed.append(cue)


# ---- compiled format (SPEC 9) ----------------------------------------------

def pstr(text):
    data = text.encode()
    return struct.pack("<H", len(data)) + data


def pprops(props):
    return struct.pack("<H", len(props)) + b"".join(pstr(k) + pstr(v) for k, v in props.items())


def rgb(colour):
    return bytes.fromhex(colour[1:])


def chunk(kind, payload):
    return struct.pack("<4sI", kind, len(payload)) + payload + struct.pack("<I", zlib.crc32(kind + payload))


def encode(doc):
    names = list(doc["characters"])
    for scene in doc["scenes"]:
        for cue in scene["cues"]:
            if not cue["kind"] and cue["speaker"] not in names:
                names.append(cue["speaker"])
    character = {n: i for i, n in enumerate(names)}
    region = {n: i for i, n in enumerate(doc["regions"])}
    scenes = doc["scenes"]
    head = struct.pack("<HHIII", *doc["aspect"], scenes[-1]["end"] if scenes else 0,
                       len(scenes), sum(len(s["cues"]) for s in scenes))
    out = SIGNATURE + struct.pack("<BBH", *VERSION, 0)
    out += chunk(b"HEAD", head + pstr(doc["meta"]["language"]))
    out += chunk(b"META", pprops(doc["meta"]))
    payload = struct.pack("<H", len(names))
    for n in names:
        c = doc["characters"].get(n)
        payload += bytes([1 if c else 0]) + (rgb(c["colour"]) if c else bytes(3)) + pstr(n)
        payload += pprops({k: v for k, v in c["props"].items() if k != "colour"} if c else {})
    out += chunk(b"CHAR", payload)
    payload = bytes([len(region)])
    for n, r in doc["regions"].items():
        payload += struct.pack("<B4HBB", r["default"], *r["box"], ALIGNS.index(r["align"]),
                               ANCHORS.index(r["anchor"])) + pstr(n)
    out += chunk(b"REGN", payload)
    bodies = []
    for i, scene in enumerate(scenes):
        body = struct.pack("<III", i, scene["start"], scene["end"]) + pstr(scene["name"])
        body += struct.pack("<I", len(scene["cues"]))
        for c in scene["cues"]:
            who = 0xFFFF if c["kind"] else character[c["speaker"]]
            align = ALIGNS.index(doc["regions"][c["region"]]["align"])
            body += struct.pack("<IIHBB", c["start"], c["stop"], who, c["kind"], region[c["region"]])
            body += rgb(c["colour"]) + struct.pack("<B4HB", align, *c["box"], len(c["lines"]))
            body += b"".join(map(pstr, c["lines"]))
        bodies.append(chunk(b"SCNE", body))
    offset = len(out) + 12 + 4 + 16 * len(scenes)
    index = struct.pack("<I", len(scenes))
    for scene, body in zip(scenes, bodies):
        index += struct.pack("<QII", offset, scene["start"], scene["end"])
        offset += len(body)
    return out + chunk(b"INDX", index) + b"".join(bodies) + chunk(b"ENDC", b"")


class Reader:
    def __init__(self, data):
        self.data, self.pos = data, 0

    def take(self, n):
        if self.pos + n > len(self.data):
            raise PC2Error("truncated data")
        self.pos += n
        return self.data[self.pos - n:self.pos]

    def get(self, fmt):
        values = struct.unpack("<" + fmt, self.take(struct.calcsize("<" + fmt)))
        return values if len(values) > 1 else values[0]

    def str(self):
        try:
            return self.take(self.get("H")).decode()
        except UnicodeDecodeError:
            raise PC2Error("invalid UTF-8")

    def props(self):
        return {self.str(): self.str() for _ in range(self.get("H"))}

    def colour(self):
        return "#" + self.take(3).hex().upper()


def decode_scene(r):
    index, start, end = r.get("III")
    scene = {"index": index, "start": start, "end": end, "name": r.str(), "cues": []}
    for _ in range(r.get("I")):
        start, stop, who, kind, region = r.get("IIHBB")
        colour = r.colour()
        align, x, y, w, h, count = r.get("B4HB")
        if x + w > FULL or y + h > FULL or stop <= start or not count:
            raise PC2Error("subtitle box, lines or timing out of range")
        scene["cues"].append({"start": start, "stop": stop, "character": who, "kind": kind,
                              "region": region, "colour": colour, "align": align,
                              "box": (x, y, w, h), "lines": [r.str() for _ in range(count)]})
    return scene


def decode(data):
    r = Reader(data)
    if r.take(8) != SIGNATURE:
        raise PC2Error("not a compiled PC2 file")
    if r.get("BBH")[0] != VERSION[0]:
        raise PC2Error("unsupported major version")
    out = {"characters": [], "regions": [], "index": [], "scenes": []}
    while True:
        offset = r.pos
        kind, length = r.get("4sI")
        payload = r.take(length)
        if r.get("I") != zlib.crc32(kind + payload):
            raise PC2Error(f"bad checksum at byte {offset}")
        p = Reader(payload)
        if kind == b"HEAD":
            w, h, duration, scenes, cues = p.get("HHIII")
            out["head"] = {"aspect": (w, h), "duration": duration, "scenes": scenes,
                           "cues": cues, "language": p.str()}
        elif kind == b"META":
            out["meta"] = p.props()
        elif kind == b"CHAR":
            for _ in range(p.get("H")):
                key = bool(p.get("B") & 1)
                out["characters"].append({"key": key, "colour": p.colour(), "name": p.str(), "props": p.props()})
        elif kind == b"REGN":
            for _ in range(p.get("B")):
                f, x, y, w, h, align, anchor = p.get("B4HBB")
                out["regions"].append({"default": bool(f & 1), "box": (x, y, w, h), "align": align,
                                       "anchor": anchor, "name": p.str()})
        elif kind == b"INDX":
            out["index"] = [p.get("QII") for _ in range(p.get("I"))]
        elif kind == b"SCNE":
            out["scenes"].append(dict(decode_scene(p), offset=offset))
        elif kind == b"ENDC":
            for cue in (c for s in out["scenes"] for c in s["cues"]):
                if (cue["region"] >= len(out["regions"])
                        or not (cue["kind"] or cue["character"] < len(out["characters"]))):
                    raise PC2Error("subtitle refers to a missing character or region")
            return out


def compile_source(data):
    """Returns (compiled bytes or None, report)."""
    report = Report()
    doc = parse(data, report)
    if doc["regions"]:
        resolve(doc, report)
    return (None if report.errors else encode(doc)), report


def main(argv):
    if len(argv) < 2 or (argv[0], len(argv)) not in (("check", 2), ("compile", 3), ("dump", 2)):
        print(__doc__, file=sys.stderr)
        return 2
    with open(argv[1], "rb") as f:
        data = f.read()
    if argv[0] == "dump":
        try:
            print(json.dumps(decode(data), indent=2, ensure_ascii=False))
        except PC2Error as e:
            print(f"{argv[1]}: {e}", file=sys.stderr)
            return 1
        return 0
    compiled, report = compile_source(data)
    for line in report.lines(argv[1]):
        print(line, file=sys.stderr)
    if compiled is None:
        return 1
    if argv[0] == "compile":
        with open(argv[2], "wb") as f:
            f.write(compiled)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
