// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "pc2.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <regex>
#include <set>
#include <tuple>
#include <utility>

#include "unicode.h"

namespace pc2 {

const std::vector<NamedColour> kColours = {
    {"white", 0xFFFFFF}, {"yellow", 0xFFFF00}, {"cyan", 0x00FFFF}, {"green", 0x00FF00},
    {"orange", 0xFFA500}, {"pink", 0xFF9ECF}, {"blue", 0x8AB8FF}, {"lavender", 0xC8A2FF},
};
const std::vector<RegionInfo> kDefaultRegions = {
    {"top-left", {500, 500, 4000, 2000}, Left, Top, true},
    {"top", {1500, 500, 7000, 2000}, Centre, Top, true},
    {"top-right", {5500, 500, 4000, 2000}, Right, Top, true},
    {"left", {500, 3000, 4000, 4000}, Left, Middle, true},
    {"right", {5500, 3000, 4000, 4000}, Right, Middle, true},
    {"bottom-left", {500, 7500, 4000, 2000}, Left, Bottom, true},
    {"bottom", {1500, 7500, 7000, 2000}, Centre, Bottom, true},
    {"bottom-right", {5500, 7500, 4000, 2000}, Right, Bottom, true},
};

namespace {

const char* const kFallback[] = {"bottom", "top", "bottom-left", "bottom-right",
                                 "top-left", "top-right", "left", "right"};
const std::vector<std::string> kFileKeys = {"title", "description", "language", "aspect", "palette",
                                            "imdb", "season", "episode", "author", "created"};
const std::vector<std::string> kCharacterKeys = {"colour", "actor", "description", "imdb"};
const std::vector<std::string> kRegionKeys = {"x", "y", "width", "height", "align", "anchor", "description"};
const char* const kNote = "\xE2\x99\xAA";   // U+266A

template <class C, class V>
bool contains(const C& c, const V& v) { return std::find(c.begin(), c.end(), v) != c.end(); }

bool blank(char c) { return c == ' ' || c == '\t'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool lower(char c) { return c >= 'a' && c <= 'z'; }

std::string_view strip(std::string_view s) {
    while (!s.empty() && blank(s.front())) s.remove_prefix(1);
    while (!s.empty() && blank(s.back())) s.remove_suffix(1);
    return s;
}

bool startsWith(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
bool endsWith(std::string_view s, std::string_view p) {
    return s.size() >= p.size() && s.substr(s.size() - p.size()) == p;
}

std::vector<std::string_view> split(std::string_view s, char at) {
    std::vector<std::string_view> out;
    for (;;) {
        size_t i = s.find(at);
        out.push_back(s.substr(0, i));
        if (i == std::string_view::npos) return out;
        s.remove_prefix(i + 1);
    }
}

std::string quote(std::string_view s) { return "'" + std::string(s) + "'"; }

// "key: value". False if the line does not have that form.
bool splitKey(std::string_view line, std::string& key, std::string& value) {
    size_t n = 0;
    while (n < line.size() && (lower(line[n]) || (n && (digit(line[n]) || line[n] == '-')))) ++n;
    size_t colon = n;
    while (colon < line.size() && blank(line[colon])) ++colon;
    if (!n || colon == line.size() || line[colon] != ':') return false;
    key = line.substr(0, n);
    value = strip(line.substr(colon + 1));
    return true;
}

// Reads a time at the start of s and removes it.
bool takeTime(std::string_view& s, Ms& out) {
    size_t h = 0;
    while (h < s.size() && digit(s[h])) ++h;
    if (h < 2 || h > 3 || s.size() < h + 10) return false;
    std::string_view r = s.substr(h, 10);   // ":MM:SS.mmm"
    for (size_t i : {1, 2, 4, 5, 7, 8, 9})
        if (!digit(r[i])) return false;
    if (r[0] != ':' || r[3] != ':' || r[6] != '.' || r[1] > '5' || r[4] > '5') return false;
    auto number = [](std::string_view d) { Ms v = 0; for (char c : d) v = v * 10 + (c - '0'); return v; };
    out = ((number(s.substr(0, h)) * 60 + number(r.substr(1, 2))) * 60 + number(r.substr(4, 2))) * 1000
          + number(r.substr(7, 3));
    s.remove_prefix(h + 10);
    return true;
}

bool takeBlanks(std::string_view& s) {
    size_t n = 0;
    while (n < s.size() && blank(s[n])) ++n;
    s.remove_prefix(n);
    return n > 0;
}

bool unescape(std::string_view in, std::string& out) {
    out.clear();
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '\\') { out += in[i]; continue; }
        if (++i == in.size() || (in[i] != 'n' && in[i] != '\\')) return false;
        out += in[i] == 'n' ? '\n' : '\\';
    }
    return true;
}

std::string escape(std::string_view in) {
    std::string out;
    for (char c : in) {
        if (c == '\n') out += "\\n";
        else if (c == '\\') out += "\\\\";
        else out += c;
    }
    return out;
}

std::string collapse(std::string_view s) {   // runs of spaces and tabs become one space
    std::string out;
    for (char c : strip(s)) {
        if (blank(c)) { if (out.back() != ' ') out += ' '; }
        else out += c;
    }
    return out;
}

void checkContrast(uint32_t colour, int line, Report& report) {
    double ratio = contrastWithBlack(colour);
    if (ratio < 4.5) {
        char buf[120];
        std::snprintf(buf, sizeof buf, "%s has low contrast on black (%.1f:1, needs 4.5:1)",
                      colourHex(colour).c_str(), ratio);
        report.add("W204", line, buf);
    }
}

std::optional<int> parsePercent(std::string_view s) {
    if (s.empty() || s.back() != '%') return {};
    s.remove_suffix(1);
    size_t dot = s.find('.');
    std::string_view whole = s.substr(0, dot), part = dot == s.npos ? "0" : s.substr(dot + 1);
    if (whole.empty() || whole.size() > 3 || part.empty() || part.size() > 2) return {};
    for (std::string_view d : {whole, part}) for (char c : d) if (!digit(c)) return {};
    int units = 0;
    for (char c : whole) units = units * 10 + (c - '0');
    return units * 100 + (part[0] - '0') * 10 + (part.size() > 1 ? part[1] - '0' : 0);
}

// ---- parsing (SPEC 3 to 6) ------------------------------------------------------------

struct Parser {
    Document doc;
    Report& report;
    Comments pending;

    Comments take() { return std::exchange(pending, {}); }

    void run(std::string_view data);
    void metadataLine(Block*& block, bool& inRegion, bool indented, std::string_view line, int n);
    void subtitleLine(std::string_view line, int n);
};

void Parser::run(std::string_view data) {
    if (startsWith(data, "\xEF\xBB\xBF")) data.remove_prefix(3);
    std::u32string wide;
    if (!decodeUtf8(data, wide)) {
        report.drop("E002", 1, "file is not valid UTF-8");
        return;
    }
    const std::string text = encodeUtf8(nfc(wide));
    std::vector<std::string_view> lines = split(text, '\n');
    for (size_t i = 0; i + 1 < lines.size(); ++i)
        if (endsWith(lines[i], "\r")) lines[i].remove_suffix(1);

    static const std::regex header("PC2 0*1\\.[0-9]+[ \t]*");
    if (lines[0].size() > 200 || !std::regex_match(lines[0].begin(), lines[0].end(), header)) {
        report.drop("E001", 1, "first line must be 'PC2 1.0'");
        return;
    }

    int section = 0;   // 0 none, 1 metadata, 2 subtitles
    Block* block = nullptr;
    bool inRegion = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const int n = int(i) + 1;
        std::string_view raw = lines[i], line = strip(raw);
        if (line.empty()) continue;
        if (line[0] == '#') {
            pending.emplace_back(line);
            continue;
        }
        std::u32string decoded;
        decodeUtf8(line, decoded);
        if (line.size() > 65535 || std::any_of(decoded.begin(), decoded.end(), isForbiddenControl)) {
            report.drop("E003", n, "line is too long or contains control characters");
            continue;
        }
        if (line == "[metadata]" || line == "[subtitles]") {
            int next = line == "[metadata]" ? 1 : 2;
            if (next != section + 1) report.drop("E004", n, "unexpected section " + std::string(line));
            if (next == 1) doc.head = take(); else doc.metaTail = take();
            section = next;
            block = nullptr;
        } else if (section == 1) {
            const bool indented = blank(raw[0]);
            metadataLine(block, inRegion, indented, line, n);
        } else if (section == 2) {
            subtitleLine(line, n);
        } else {
            report.drop("E003", n, "content before [metadata]");
        }
    }
    if (section != 2) report.drop("E004", int(lines.size()), "file must have [metadata] then [subtitles]");
    doc.tail = take();
}

// The details of a character or region whose own line was rejected are still
// checked, but go to a scratch block that is not kept.
void Parser::metadataLine(Block*& block, bool& inRegion, bool indented,
                          std::string_view line, int n) {
    static Block scratch;
    std::string_view word = line.substr(0, line.find(' '));
    if (!indented && (word == "character" || word == "region")) {
        inRegion = word == "region";
        std::string name(strip(line.substr(word.size())));
        std::vector<Block>& list = inRegion ? doc.regions : doc.characters;
        bool discard = true;
        if (!inRegion && (name.empty() || contains(name, '|') || name[0] == '@')) {
            report.drop("E006", n, "character name is empty, contains '|' or starts with '@'");
        } else if (!inRegion && doc.character(name)) {
            report.drop("E007", n, "character " + quote(name) + " is declared twice");
        } else if (inRegion && !isRegionName(name)) {
            report.drop("E006", n, "region names use a-z, 0-9 and '-', starting with a letter");
        } else {
            discard = false;
            list.push_back({name, {}, n, take()});
            block = &list.back();
        }
        if (discard) {
            scratch = {};
            block = &scratch;
        }
        return;
    }
    std::string key, value;
    if (!splitKey(line, key, value)) {
        report.drop("E003", n, "expected 'key: value', 'character NAME' or 'region NAME'");
        return;
    }
    if (key == "color") key = "colour";
    if (indented && !block) {
        report.drop("E003", n, "indented line does not belong to a character or region");
        return;
    }
    if (!indented) block = nullptr;
    std::vector<Prop>& target = indented ? block->props : doc.meta;
    const auto& known = !indented ? kFileKeys : inRegion ? kRegionKeys : kCharacterKeys;
    if (std::any_of(target.begin(), target.end(), [&](const Prop& p) { return !p.ignored && p.key == key; })) {
        report.drop("E007", n, quote(key) + " is given twice");
    } else if (value.empty()) {
        report.drop("E006", n, quote(key) + " is empty");
    } else {
        bool ignored = !contains(known, key) && !startsWith(key, "x-");
        if (ignored)
            report.add("W001", n, "unknown key " + quote(key) + " ignored; custom keys start with 'x-'");
        target.push_back({key, value, ignored, n, take()});
    }
}

void Parser::subtitleLine(std::string_view line, int n) {
    if (line == "scene" || startsWith(line, "scene ")) {
        doc.scenes.push_back({std::string(strip(line.substr(5))), {}, {}, n, take()});
        return;
    }
    if (doc.scenes.empty()) {
        report.drop("E003", n, "subtitle appears before the first 'scene' line");
        return;
    }
    Scene& scene = doc.scenes.back();
    if (startsWith(line, "colour ") || startsWith(line, "color ")) {
        std::string_view rest = line.substr(line.find(' ') + 1);
        size_t colon = rest.rfind(':');
        if (colon == rest.npos || !scene.cues.empty()) {
            report.drop("E003", n, "write 'colour NAME: COLOUR' before the scene's first subtitle");
            return;
        }
        std::string name(strip(rest.substr(0, colon)));
        auto colour = parseColour(rest.substr(colon + 1));
        if (!colour || name.empty() || name[0] == '@') {
            report.drop("E006", n, "invalid character name or colour");
            return;
        }
        bool shared = false;
        for (const SceneColour& c : scene.colours) {
            if (c.name == name) {
                report.drop("E007", n, quote(name) + " already has a colour for this scene");
                return;
            }
            shared |= parseColour(c.value) == colour;
        }
        if (shared)
            report.add("W203", n, colourHex(*colour) + " is already set for another character in this scene");
        checkContrast(*colour, n, report);
        scene.colours.push_back({name, std::string(strip(rest.substr(colon + 1))), n, take()});
        return;
    }
    Cue cue;
    std::string_view s = line;
    bool ok = takeTime(s, cue.start) && takeBlanks(s) && startsWith(s, "-->");
    if (ok) s.remove_prefix(3);
    ok = ok && takeBlanks(s) && takeTime(s, cue.stop);
    if (ok) takeBlanks(s);
    std::vector<std::string_view> f;
    if (ok && startsWith(s, "|")) f = split(s.substr(1), '|');
    if (f.size() < 3) {
        report.drop("E003", n, "expected 'START --> STOP | CHARACTER | REGION | TEXT'");
        return;
    }
    cue.speaker = strip(f[0]);
    cue.region = strip(f[1]);
    std::string text;
    if (!unescape(strip(s.substr(size_t(f[2].data() - s.data()))), text)) {
        report.drop("E003", n, "the only escapes are \\n and \\\\");
        return;
    }
    if (cue.speaker.empty() || (cue.speaker[0] == '@' && !soundKind(cue.speaker)))
        report.add("E006", n, "character is empty or an unknown '@' name", int(scene.cues.size()));
    bool first = true;
    for (std::string_view part : split(text, '\n')) {
        std::string tidy = collapse(part);
        if (tidy.empty()) {
            report.drop("E006", n, "text is empty or has an empty line");
            return;
        }
        if (!first) cue.text += '\n';
        first = false;
        cue.text += tidy;
    }
    const int index = int(scene.cues.size());
    if (cue.stop <= cue.start) report.add("E101", n, "stop must be later than start", index);
    if (index && cue.start < scene.cues.back().start)
        report.add("W304", n, "subtitle is out of time order and has been sorted", index);
    cue.line = n;
    cue.lead = take();
    scene.cues.push_back(std::move(cue));
}

void customRegion(Context& ctx, const Block& b, Report& report) {
    for (const RegionInfo& r : ctx.regions) {
        if (r.name != b.name) continue;
        if (r.isDefault)
            report.add("W101", b.line, quote(b.name) + " is a default region and cannot be overridden; "
                                       "this definition is ignored");
        else
            report.add("E007", b.line, "region " + quote(b.name) + " is declared twice");
        return;
    }
    RegionInfo r;
    r.name = b.name;
    bool ok = true;
    int* fields[] = {&r.box.x, &r.box.y, &r.box.w, &r.box.h};
    const char* keys[] = {"x", "y", "width", "height"};
    for (int i = 0; i < 4; ++i) {
        const Prop* p = b.find(keys[i]);
        std::optional<int> v = p ? parsePercent(p->value) : std::nullopt;
        if (!p) report.add("E005", b.line, "region " + quote(b.name) + " has no " + keys[i]);
        else if (!v) report.add("E006", p->line, std::string(keys[i]) + " must be a percentage such as 12.5%");
        if (v) *fields[i] = *v; else ok = false;
    }
    const Prop* a = b.find("align");
    const Prop* v = b.find("anchor");
    std::string align = a ? a->value : "centre", anchor = v ? v->value : "bottom";
    r.align = align == "left" ? Left : align == "centre" || align == "center" ? Centre : align == "right" ? Right : -1;
    r.anchor = anchor == "top" ? Top : anchor == "middle" ? Middle : anchor == "bottom" ? Bottom : -1;
    if (r.align < 0 || r.anchor < 0) {
        report.add("E006", b.line, "align is left/centre/right; anchor is top/middle/bottom");
        return;
    }
    if (!ok) return;
    ctx.regions.push_back(r);
    const Rect& q = r.box;
    if (q.x + q.w > kFull || q.y + q.h > kFull || ctx.columns(r) < 2 || q.h < ctx.lineHeight) {
        report.add("E105", b.line, "region " + quote(b.name) + " is outside the picture or too small for one line");
        return;
    }
    if (q.x < kSafeMin || q.y < kSafeMin || q.x + q.w > kSafeMax || q.y + q.h > kSafeMax)
        report.add("W103", b.line, "region " + quote(b.name) + " extends outside the safe area");
    for (const RegionInfo& d : kDefaultRegions) {
        const Rect& o = d.box;
        int64_t w = std::max(0, std::min(q.x + q.w, o.x + o.w) - std::max(q.x, o.x));
        int64_t h = std::max(0, std::min(q.y + q.h, o.y + o.h) - std::max(q.y, o.y));
        if (w * h * 2 >= std::min(int64_t(q.w) * q.h, int64_t(o.w) * o.h))
            report.add("W102", b.line, "region " + quote(b.name) + " covers the same area as default region "
                                       + quote(d.name) + "; consider using that instead");
    }
}

// ---- layout (SPEC 7) ----------------------------------------------------------------------

struct Fit { Rect box; Wrapped text; std::vector<int> blockers; };

std::optional<Fit> fit(const Context& ctx, const RegionInfo& r, std::string_view text,
                       const std::vector<PlacedCue>& cues, const std::vector<int>& active) {
    Fit f;
    f.text = wrap(text, ctx.columns(r));
    const Rect& q = r.box;
    const int64_t w = int64_t(f.text.widest + 1) * ctx.cellWidth;
    const int64_t h = int64_t(f.text.lines.size()) * ctx.lineHeight;
    if (w > q.w || h > q.h || f.text.lines.size() > 255) return {};
    f.box.w = int(w);
    f.box.h = int(h);
    f.box.x = r.align == Left ? q.x : r.align == Right ? q.x + q.w - f.box.w : q.x + (q.w - f.box.w) / 2;
    f.box.y = r.anchor == Top ? q.y : r.anchor == Bottom ? q.y + q.h - f.box.h : q.y + (q.h - f.box.h) / 2;
    for (;;) {
        auto hit = std::find_if(active.begin(), active.end(),
                                [&](int i) { return intersects(f.box, cues[i].box); });
        if (hit == active.end()) return f;
        f.blockers.push_back(*hit);
        const Rect& o = cues[*hit].box;
        f.box.y = r.anchor == Bottom ? o.y - f.box.h : o.y + o.h;
        if (f.box.y < q.y || f.box.y + f.box.h > q.y + q.h) return {};
    }
}

void assignColours(const Context& ctx, const Scene& scene, ResolvedScene& out, Report& report) {
    std::vector<uint32_t> declared;
    for (const auto& c : ctx.characters) if (c.second) declared.push_back(*c.second);
    auto& assigned = out.colours;
    for (const SceneColour& c : scene.colours)
        if (auto v = parseColour(c.value)) assigned[c.name] = *v;
    std::map<uint32_t, int> lastUsed;
    for (size_t order = 0; order < out.cues.size(); ++order) {
        PlacedCue& cue = out.cues[order];
        if (cue.kind) {
            cue.colour = kSoundColour;
            continue;
        }
        if (!assigned.count(cue.speaker)) {
            const int line = scene.cues[cue.source].line;
            auto known = ctx.characters.find(cue.speaker);
            std::optional<uint32_t> own = known == ctx.characters.end() ? std::nullopt : known->second;
            std::set<uint32_t> used;
            for (const auto& a : assigned) used.insert(a.second);
            uint32_t colour = 0;
            if (own && !used.count(*own)) {
                colour = *own;
            } else {
                std::vector<uint32_t> free;
                for (uint32_t c : ctx.palette) if (!used.count(c)) free.push_back(c);
                auto unclaimed = std::find_if(free.begin(), free.end(),
                                              [&](uint32_t c) { return !contains(declared, c); });
                if (unclaimed != free.end()) {
                    colour = *unclaimed;
                } else if (!free.empty()) {
                    colour = free[0];
                } else {
                    auto last = [&](uint32_t c) { auto i = lastUsed.find(c); return i == lastUsed.end() ? -1 : i->second; };
                    colour = *std::min_element(ctx.palette.begin(), ctx.palette.end(),
                                               [&](uint32_t a, uint32_t b) { return last(a) < last(b); });
                    report.add("W202", line, "no unused colours left in this scene; " + quote(cue.speaker)
                                             + " shares " + colourName(colour), cue.source);
                }
                if (own)
                    report.add("W201", line, colourName(*own) + " is in use, so " + quote(cue.speaker) + " is "
                                             + colourName(colour) + " until the next scene", cue.source);
            }
            assigned[cue.speaker] = colour;
        }
        cue.colour = assigned[cue.speaker];
        lastUsed[cue.colour] = int(order);
    }
}

void place(const Context& ctx, const Scene& scene, ResolvedScene& out, Report& report) {
    std::vector<int> placed;
    for (int i = 0; i < int(out.cues.size()); ++i) {
        PlacedCue& cue = out.cues[i];
        const Cue& source = scene.cues[cue.source];
        const int wanted = ctx.regionIndex(source.region);
        if (wanted < 0) {
            report.add("E103", source.line, "unknown region " + quote(source.region), cue.source);
            continue;
        }
        if (cue.stop <= cue.start) continue;
        std::vector<int> active, order{wanted};
        for (int p : placed) if (out.cues[p].stop > cue.start) active.push_back(p);
        for (const char* name : kFallback) if (source.region != name) order.push_back(ctx.regionIndex(name));
        const std::string text = displayText(source);
        std::optional<Fit> f;
        for (int r : order) {
            if ((f = fit(ctx, ctx.regions[r], text, out.cues, active))) {
                cue.region = r;
                break;
            }
        }
        if (!f) {
            report.add("E104", source.line, "no region can show this subtitle without overlapping another", cue.source);
            continue;
        }
        cue.box = f->box;
        cue.lines = f->text.lines;
        cue.align = ctx.regions[cue.region].align;
        if (cue.region != wanted) {
            report.add("W302", source.line, "no room in " + quote(source.region) + "; subtitle moved to "
                                            + quote(ctx.regions[cue.region].name), cue.source);
        } else {
            for (int b : f->blockers) {
                const PlacedCue& other = out.cues[b];
                if (other.region == cue.region) continue;
                report.add("W301", source.line, "would overlap " + other.speaker + "'s subtitle at "
                           + formatTime(other.start) + " in " + quote(ctx.regions[other.region].name)
                           + "; shifted clear of it", cue.source);
                break;
            }
        }
        if (f->text.broken)
            report.add("W303", source.line, "a word is wider than the region and has been split", cue.source);
        placed.push_back(i);
    }
}

// ---- compiled format (SPEC 9) ---------------------------------------------------------------

struct Writer {
    std::string out;
    void num(uint64_t v, int bytes) { while (bytes--) { out += char(v & 0xFF); v >>= 8; } }
    void u8(uint64_t v) { num(v, 1); }
    void u16(uint64_t v) { num(v, 2); }
    void u32(uint64_t v) { num(v, 4); }
    void rgb(uint32_t c) { u8(c >> 16); u8(c >> 8); u8(c); }
    void str(std::string_view s) { u16(s.size()); out += s; }
    void rect(const Rect& r) { u16(r.x); u16(r.y); u16(r.w); u16(r.h); }
    void props(const std::vector<Prop>& list, std::string_view skip = {}) {
        std::vector<const Prop*> keep;
        for (const Prop& p : list) if (!p.ignored && p.key != skip) keep.push_back(&p);
        u16(keep.size());
        for (const Prop* p : keep) { str(p->key); str(p->value); }
    }
};

uint32_t crc32(std::string_view data) {
    static const auto table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : data) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}

std::string chunk(const char* type, const Writer& payload) {
    Writer w;
    w.out = type;
    w.u32(payload.out.size());
    w.out += payload.out;
    w.u32(crc32(std::string(type) + payload.out));
    return w.out;
}

void writeComments(std::string& out, const Comments& lead, const char* indent = "") {
    for (const std::string& c : lead) out += indent + c + "\n";
}

void writeProps(std::string& out, const std::vector<Prop>& props, const char* indent) {
    for (const Prop& p : props) {
        writeComments(out, p.lead, indent);
        out += indent + p.key + ": " + p.value + "\n";
    }
}

const Prop* findProp(const std::vector<Prop>& props, std::string_view key) {
    for (const Prop& p : props) if (!p.ignored && p.key == key) return &p;
    return nullptr;
}

const Block* findBlock(const std::vector<Block>& blocks, std::string_view name) {
    for (const Block& b : blocks) if (b.name == name) return &b;
    return nullptr;
}

}  // namespace

// ---- public ------------------------------------------------------------------------------------

void Report::add(const char* code, int line, std::string message, int cue) {
    items.push_back({code, line, std::move(message), false, cue});
}
void Report::drop(const char* code, int line, std::string message) {
    items.push_back({code, line, std::move(message), true, -1});
}
bool Report::hasErrors() const {
    return std::any_of(items.begin(), items.end(), [](const Diagnostic& d) { return d.isError(); });
}
void Report::sort() {
    std::stable_sort(items.begin(), items.end(), [](const Diagnostic& a, const Diagnostic& b) {
        return std::tie(a.line, a.code) < std::tie(b.line, b.code);
    });
}

const Prop* Block::find(std::string_view key) const { return findProp(props, key); }
const Prop* Document::find(std::string_view key) const { return findProp(meta, key); }
const Block* Document::character(std::string_view name) const { return findBlock(characters, name); }
const Block* Document::region(std::string_view name) const { return findBlock(regions, name); }

int Context::regionIndex(std::string_view name) const {
    for (size_t i = 0; i < regions.size(); ++i) if (regions[i].name == name) return int(i);
    return -1;
}

bool intersects(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

Document parse(std::string_view data, Report& report) {
    Parser p{{}, report, {}};
    p.run(data);
    return std::move(p.doc);
}

Context checkMetadata(const Document& doc, Report& report) {
    Context ctx;
    for (const NamedColour& c : kColours) ctx.palette.push_back(c.value);

    static const std::regex language("[A-Za-z]{2,8}(-[A-Za-z0-9]{1,8})*");
    static const std::regex aspect("([1-9][0-9]{0,3}):([1-9][0-9]{0,3})");
    std::smatch m;
    const Prop* p = doc.find("language");
    if (!p) report.add("E005", 1, "metadata must give a language");
    else if (p->value.size() > 1000 || !std::regex_match(p->value, language))
        report.add("E006", p->line, "language must be a BCP 47 tag such as en-GB");
    if ((p = doc.find("aspect"))) {
        int w = 0, h = 0;
        if (p->value.size() < 10 && std::regex_match(p->value, m, aspect)) {
            w = std::stoi(m[1]);
            h = std::stoi(m[2]);
        }
        if (w && w * 4 >= h && w <= h * 4) {
            ctx.aspectW = w;
            ctx.aspectH = h;
        } else {
            report.add("E006", p->line, "aspect must be W:H, between 1:4 and 4:1");
        }
    }
    if ((p = doc.find("palette"))) {
        std::vector<uint32_t> palette;
        bool ok = true;
        for (std::string_view part : split(p->value, ',')) {
            auto c = parseColour(part);
            ok = ok && c && !contains(palette, *c);
            if (c) palette.push_back(*c);
        }
        if (ok) {
            ctx.palette = palette;
            for (uint32_t c : palette) checkContrast(c, p->line, report);
        } else {
            report.add("E006", p->line, "palette has an invalid or repeated colour");
        }
    }

    std::map<uint32_t, std::string> seen;
    for (const Block& c : doc.characters) {
        auto& slot = ctx.characters[c.name];
        p = c.find("colour");
        if (!p) {
            report.add("E005", c.line, "character " + quote(c.name) + " has no colour");
            continue;
        }
        slot = parseColour(p->value);
        if (!slot) {
            report.add("E006", p->line, quote(p->value) + " is not a colour");
            continue;
        }
        auto first = seen.emplace(*slot, c.name);
        if (!first.second)
            report.add("W203", p->line, quote(c.name) + " has the same colour as " + quote(first.first->second));
        checkContrast(*slot, p->line, report);
    }

    const int shorter = std::min(ctx.aspectW, ctx.aspectH);
    ctx.lineHeight = (540 * shorter + ctx.aspectH - 1) / ctx.aspectH;
    ctx.cellWidth = (270 * shorter + ctx.aspectW - 1) / ctx.aspectW;
    ctx.regions = kDefaultRegions;
    for (const Block& r : doc.regions) customRegion(ctx, r, report);
    if (ctx.regions.size() > 255) report.add("E006", 1, "too many regions");
    return ctx;
}

ResolvedScene resolveScene(const Context& ctx, const Scene& scene, Report& report) {
    ResolvedScene out;
    out.name = scene.name;
    for (size_t i = 0; i < scene.cues.size(); ++i) {
        const Cue& c = scene.cues[i];
        PlacedCue p;
        p.source = int(i);
        p.start = c.start;
        p.stop = c.stop;
        p.speaker = c.speaker;
        p.kind = soundKind(c.speaker);
        out.cues.push_back(p);
        out.end = std::max(out.end, c.stop);
    }
    std::stable_sort(out.cues.begin(), out.cues.end(),
                     [](const PlacedCue& a, const PlacedCue& b) { return a.start < b.start; });
    if (!out.cues.empty()) out.start = out.cues[0].start;
    assignColours(ctx, scene, out, report);
    place(ctx, scene, out, report);
    return out;
}

std::string encode(const Document& doc, const Context& ctx, const std::vector<ResolvedScene>& scenes) {
    std::vector<std::string> names;
    std::map<std::string, int> character;
    auto enlist = [&](const std::string& name) {
        if (character.emplace(name, int(names.size())).second) names.push_back(name);
    };
    for (const Block& c : doc.characters) enlist(c.name);
    size_t total = 0;
    for (const ResolvedScene& s : scenes) {
        total += s.cues.size();
        for (const PlacedCue& c : s.cues) if (!c.kind) enlist(c.speaker);
    }

    Writer start;
    start.out = std::string("\x89PC2\r\n\x1a\n", 8);
    start.u8(1); start.u8(0); start.u16(0);

    Writer head;
    head.u16(ctx.aspectW); head.u16(ctx.aspectH);
    head.u32(scenes.empty() ? 0 : scenes.back().end);
    head.u32(scenes.size()); head.u32(total);
    head.str(doc.find("language")->value);

    Writer meta;
    meta.props(doc.meta);

    Writer chars;
    chars.u16(names.size());
    for (size_t i = 0; i < names.size(); ++i) {
        const Block* c = i < doc.characters.size() ? &doc.characters[i] : nullptr;
        chars.u8(c ? 1 : 0);
        chars.rgb(c ? *ctx.characters.at(c->name) : 0);
        chars.str(names[i]);
        chars.props(c ? c->props : std::vector<Prop>{}, "colour");
    }

    Writer regions;
    regions.u8(ctx.regions.size());
    for (const RegionInfo& r : ctx.regions) {
        regions.u8(r.isDefault); regions.rect(r.box);
        regions.u8(r.align); regions.u8(r.anchor); regions.str(r.name);
    }

    std::string out = start.out + chunk("HEAD", head) + chunk("META", meta) + chunk("CHAR", chars)
                      + chunk("REGN", regions);
    std::string bodies;
    uint64_t offset = out.size() + 12 + 4 + 16 * scenes.size();
    Writer index;
    index.u32(scenes.size());
    for (size_t i = 0; i < scenes.size(); ++i) {
        const ResolvedScene& s = scenes[i];
        index.num(offset + bodies.size(), 8);
        index.u32(s.start); index.u32(s.end);
        Writer w;
        w.u32(i); w.u32(s.start); w.u32(s.end); w.str(s.name); w.u32(s.cues.size());
        for (const PlacedCue& c : s.cues) {
            w.u32(c.start); w.u32(c.stop);
            w.u16(c.kind ? 0xFFFF : character[c.speaker]);
            w.u8(c.kind); w.u8(c.region); w.rgb(c.colour); w.u8(c.align); w.rect(c.box);
            w.u8(c.lines.size());
            for (const std::string& l : c.lines) w.str(l);
        }
        bodies += chunk("SCNE", w);
    }
    return out + chunk("INDX", index) + bodies + chunk("ENDC", {});
}

Compiled compile(std::string_view source) {
    Compiled result;
    Report& report = result.report;
    result.doc = parse(source, report);
    for (const Diagnostic& d : report.items)
        if (d.code == "E001" || d.code == "E002") return result;
    Context ctx = checkMetadata(result.doc, report);
    std::vector<ResolvedScene> scenes;
    Ms previousEnd = 0;
    for (const Scene& s : result.doc.scenes) {
        if (s.cues.empty()) {
            report.add("W305", s.line, "scene has no subtitles and has been dropped");
            continue;
        }
        scenes.push_back(resolveScene(ctx, s, report));
        if (scenes.back().start < previousEnd)
            report.add("E102", s.line, "scene starts before the previous scene has finished");
        previousEnd = std::max(previousEnd, scenes.back().end);
    }
    if (!report.hasErrors()) {
        // The compiled format counts characters in a u16 and reserves 65535 for sounds.
        std::set<std::string> names;
        for (const Block& c : result.doc.characters) names.insert(c.name);
        for (const ResolvedScene& s : scenes)
            for (const PlacedCue& c : s.cues) if (!c.kind) names.insert(c.speaker);
        if (names.size() > 65535) report.add("E006", 1, "too many characters");
        else result.data = encode(result.doc, ctx, scenes);
    }
    report.sort();
    return result;
}

SceneCheck checkScene(const Document& meta, const Scene& scene, Ms previousEnd, Ms nextStart) {
    SceneCheck out;
    // Go through the source form, so that a change is judged by the same parser as a file.
    Document one = meta;
    one.scenes = {scene};
    Report parsed;
    Document doc = parse(writeDocument(one), parsed);
    std::map<int, int> cueAt;   // source line -> index in the caller's scene
    if (!doc.scenes.empty()) {
        // Cues are the last lines written, one each, apart from their comments.
        int line = doc.scenes[0].line + int(scene.colours.size());
        for (const SceneColour& c : scene.colours) line += int(c.lead.size());
        for (size_t i = 0; i < scene.cues.size(); ++i) cueAt[line += int(scene.cues[i].lead.size()) + 1] = int(i);
    }
    out.context = checkMetadata(doc, parsed);
    if (!doc.scenes.empty() && !doc.scenes[0].cues.empty()) {
        Scene& s = doc.scenes[0];
        out.resolved = resolveScene(out.context, s, parsed);
        const int firstLine = s.cues[out.resolved.cues[0].source].line;
        for (PlacedCue& c : out.resolved.cues) {
            auto it = cueAt.find(s.cues[c.source].line);
            c.source = it == cueAt.end() ? -1 : it->second;
        }
        if (previousEnd >= 0 && out.resolved.start < previousEnd)
            parsed.add("E102", firstLine, "starts before the previous scene has finished at " + formatTime(previousEnd));
        if (nextStart >= 0)
            for (const Cue& c : s.cues)
                if (c.stop > nextStart)
                    parsed.add("E102", c.line, "is still showing when the next scene starts at " + formatTime(nextStart));
    }
    for (Diagnostic d : parsed.items) {
        if (d.code == "W304") continue;   // the editor sorts when it writes
        auto it = cueAt.find(d.line);
        d.cue = it == cueAt.end() ? -1 : it->second;
        out.report.items.push_back(d);
    }
    return out;
}

std::vector<Diagnostic> introduced(const Report& before, const Report& after, int changed) {
    std::vector<Diagnostic> out;
    std::multiset<std::tuple<std::string, int, std::string>> old;
    for (const Diagnostic& d : before.items) old.insert({d.code, d.cue, d.message});
    for (const Diagnostic& d : after.items) {
        auto it = old.find({d.code, d.cue, d.message});
        const bool had = it != old.end();
        if (had) old.erase(it);
        if (!had || (changed >= 0 && d.cue == changed)) out.push_back(d);
    }
    return out;
}

std::string writeMetadata(const Document& doc) {
    std::string out;
    if (!doc.head.empty()) { writeComments(out, doc.head); out += "\n"; }
    out += "[metadata]\n";
    writeProps(out, doc.meta, "");
    for (const Block& c : doc.characters) {
        out += "\n";
        writeComments(out, c.lead);
        out += "character " + c.name + "\n";
        writeProps(out, c.props, "  ");
    }
    for (const Block& r : doc.regions) {
        out += "\n";
        writeComments(out, r.lead);
        out += "region " + r.name + "\n";
        writeProps(out, r.props, "  ");
    }
    out += "\n";
    if (!doc.metaTail.empty()) { writeComments(out, doc.metaTail); out += "\n"; }
    return out + "[subtitles]\n";
}

std::string writeScene(const Scene& scene) {
    std::string out = "\n";
    writeComments(out, scene.lead);
    out += scene.name.empty() ? "scene\n" : "scene " + scene.name + "\n";
    for (const SceneColour& c : scene.colours) {
        writeComments(out, c.lead);
        out += "colour " + c.name + ": " + c.value + "\n";
    }
    auto width = [](const std::string& s) { std::u32string w; decodeUtf8(s, w); return cells(w); };
    int who = 0, where = 0;
    for (const Cue& c : scene.cues) {
        who = std::max(who, std::min(width(c.speaker), 24));
        where = std::max(where, std::min(width(c.region), 24));
    }
    auto pad = [&](const std::string& s, int to) { return s + std::string(size_t(std::max(0, to - width(s))), ' '); };
    for (const Cue& c : scene.cues) {
        writeComments(out, c.lead);
        out += formatTime(c.start) + " --> " + formatTime(c.stop) + " | " + pad(c.speaker, who) + " | "
               + pad(c.region, where) + " | " + escape(c.text) + "\n";
    }
    return out;
}

std::string writeDocument(const Document& doc) {
    std::string out = "PC2 1.0\n\n" + writeMetadata(doc);
    for (const Scene& s : doc.scenes) out += writeScene(s);
    if (!doc.tail.empty()) { out += "\n"; writeComments(out, doc.tail); }
    return out;
}

void sortCues(Scene& scene) {
    std::stable_sort(scene.cues.begin(), scene.cues.end(),
                     [](const Cue& a, const Cue& b) { return a.start < b.start; });
}

Scene parseScene(std::string_view source) {
    Report ignored;
    Document d = parse("PC2 1.0\n[metadata]\n[subtitles]\n" + std::string(source), ignored);
    return d.scenes.empty() ? Scene{} : std::move(d.scenes[0]);
}

const std::vector<std::string>& fileKeys() { return kFileKeys; }

std::optional<uint32_t> parseColour(std::string_view text) {
    text = strip(text);
    for (const NamedColour& c : kColours) if (text == c.name) return c.value;
    if (text.size() != 7 || text[0] != '#') return {};
    uint32_t v = 0;
    for (char c : text.substr(1)) {
        int d = digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return {};
        v = v * 16 + uint32_t(d);
    }
    return v;
}

std::string colourHex(uint32_t colour) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%06X", unsigned(colour & 0xFFFFFF));
    return buf;
}

std::string colourName(uint32_t colour) {
    for (const NamedColour& c : kColours) if (c.value == colour) return c.name;
    return colourHex(colour);
}

double contrastWithBlack(uint32_t colour) {
    auto linear = [](uint32_t v) {
        double x = v / 255.0;
        return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
    };
    return (0.2126 * linear(colour >> 16 & 255) + 0.7152 * linear(colour >> 8 & 255)
            + 0.0722 * linear(colour & 255) + 0.05) / 0.05;
}

std::string formatTime(Ms t) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%02lld:%02d:%02d.%03d", static_cast<long long>(t / 3600000),
                  int(t / 60000 % 60), int(t / 1000 % 60), int(t % 1000));
    return buf;
}

std::optional<Ms> parseTime(std::string_view text) {
    Ms t = 0;
    text = strip(text);
    if (!takeTime(text, t) || !text.empty()) return {};
    return t;
}

std::string formatPercent(int units) {
    std::string s = std::to_string(units / 100);
    if (int part = units % 100) {
        s += "." + std::string(part < 10 ? "0" : "") + std::to_string(part);
        if (s.back() == '0') s.pop_back();
    }
    return s + "%";
}

std::string cleanLine(std::string_view text) {
    std::u32string wide, kept;
    if (!decodeUtf8(text, wide)) return {};
    for (char32_t c : nfc(wide)) kept += isForbiddenControl(c) ? U' ' : c;
    return collapse(encodeUtf8(kept));
}

std::string cleanText(std::string_view text) {
    std::string out;
    for (std::string_view line : split(text, '\n')) {
        std::string tidy = cleanLine(line);
        if (tidy.empty()) continue;
        if (!out.empty()) out += '\n';
        out += tidy;
    }
    return out;
}

std::string speakerProblem(const std::string& name) {
    if (name.empty()) return "Choose or type a character name.";
    if (contains(name, '|')) return "A name cannot contain '|'.";
    if (name[0] == '@' && !soundKind(name)) return "Names starting with '@' are reserved. Use @sfx or @music for sounds.";
    return {};
}

bool isRegionName(std::string_view name) { return isKey(name); }

bool isKey(std::string_view key) {
    if (key.empty() || !lower(key[0])) return false;
    return std::all_of(key.begin(), key.end(), [](char c) { return lower(c) || digit(c) || c == '-'; });
}

int soundKind(std::string_view speaker) { return speaker == "@sfx" ? 1 : speaker == "@music" ? 2 : 0; }

std::string displayText(const Cue& cue) {
    const int kind = soundKind(cue.speaker);
    if (kind == 1 && !(startsWith(cue.text, "[") && endsWith(cue.text, "]"))) return "[" + cue.text + "]";
    if (kind == 2 && !(startsWith(cue.text, kNote) && endsWith(cue.text, kNote)))
        return std::string(kNote) + " " + cue.text + " " + kNote;
    return cue.text;
}

Wrapped wrap(std::string_view text, int limit) {
    Wrapped out;
    auto emit = [&](std::u32string& line, int width) {
        out.lines.push_back(encodeUtf8(line));
        out.widest = std::max(out.widest, width);
        line.clear();
    };
    std::u32string all;
    decodeUtf8(text, all);
    std::u32string_view rest = all;
    for (bool more = true; more;) {
        size_t end = rest.find(U'\n');
        std::u32string_view paragraph = rest.substr(0, end);
        more = end != rest.npos;
        if (more) rest.remove_prefix(end + 1);

        std::u32string line;
        int width = 0;
        for (bool words = true; words;) {
            size_t space = paragraph.find(U' ');
            std::u32string_view word = paragraph.substr(0, space);
            words = space != paragraph.npos;
            if (words) paragraph.remove_prefix(space + 1);
            const int w = cells(word);
            if (!line.empty() && width + 1 + w <= limit) {
                line += U' ';
                line += word;
                width += 1 + w;
                continue;
            }
            if (!line.empty()) emit(line, width);
            width = 0;
            for (char32_t c : word) {
                const int cw = cellWidth(c);
                if (!line.empty() && width + cw > limit) {
                    emit(line, width);
                    width = 0;
                    out.broken = true;
                }
                line += c;
                width += cw;
            }
        }
        emit(line, width);
    }
    return out;
}

std::optional<Rect> boxIn(const Context& ctx, const RegionInfo& region, std::string_view display) {
    auto f = fit(ctx, region, display, {}, {});
    if (!f) return {};
    return f->box;
}

RegionInfo regionForBox(const Context& ctx, const Rect& box, int align) {
    // A region exactly as wide as the box wraps the text the same way. It needs room
    // for two cells (E105) even when the text is a single one.
    RegionInfo r;
    r.box = box;
    r.box.w = std::max(box.w, 3 * ctx.cellWidth);
    if (align == Right) r.box.x = box.x + box.w - r.box.w;
    else if (align == Centre) r.box.x = box.x - (r.box.w - box.w) / 2;
    r.box.x = std::clamp(r.box.x, 0, kFull - r.box.w);
    r.box.y = std::clamp(r.box.y, 0, kFull - r.box.h);
    r.align = align;
    r.anchor = Top;
    return r;
}

Block regionBlock(const RegionInfo& r) {
    static const char* const aligns[] = {"left", "centre", "right"};
    static const char* const anchors[] = {"top", "middle", "bottom"};
    auto prop = [](const char* k, std::string v) { Prop p; p.key = k; p.value = std::move(v); return p; };
    Block b;
    b.name = r.name;
    b.props = {prop("x", formatPercent(r.box.x)), prop("y", formatPercent(r.box.y)),
               prop("width", formatPercent(r.box.w)), prop("height", formatPercent(r.box.h)),
               prop("align", aligns[r.align]), prop("anchor", anchors[r.anchor])};
    return b;
}

}  // namespace pc2
