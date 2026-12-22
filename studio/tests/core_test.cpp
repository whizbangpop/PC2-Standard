// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// Tests for the parts of the core that tools/pc2.py has no equivalent of.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "edit.h"
#include "pc2.h"
#include "unicode.h"
#include "workfile.h"

using namespace pc2;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool has(const std::vector<Diagnostic>& list, const char* code) {
    for (const Diagnostic& d : list) if (d.code == code) return true;
    return false;
}

static Document document(const std::string& body, const std::string& meta = {}) {
    Report r;
    Document d = parse("PC2 1.0\n[metadata]\nlanguage: en\n" + meta + "[subtitles]\n" + body, r);
    for (const Diagnostic& i : r.items) CHECK(!i.dropped);
    return d;
}

static Edit edit(const char* who, Ms start, Ms stop, const char* text = "Hello", const char* region = "bottom") {
    Edit e;
    e.cue.speaker = who; e.cue.start = start; e.cue.stop = stop; e.cue.text = text; e.cue.region = region;
    return e;
}

static void edits() {
    Document d = document("scene\n00:00:01.000 --> 00:00:03.000 | Ann | bottom | Hi\n"
                          "00:00:02.000 --> 00:00:04.000 | Bob | bottom | Yo\n",
                          "character Ann\n colour: white\ncharacter Bob\n colour: yellow\n");
    const Scene s = d.scenes[0];
    EditResult r = tryEdit(d, s, edit("Cy", 2500, 3500));
    CHECK(r.legal && r.introduced.empty() && r.cue == 2);
    CHECK(r.check.resolved.cues.size() == 3);

    // Colour overrides: legal, legal with a warning, and not legal.
    Edit e = edit("Cy", 5000, 6000);
    e.colour = "green";
    CHECK(tryEdit(d, s, e).introduced.empty());
    e.colour = "white";   // Ann loses her colour for the scene
    r = tryEdit(d, s, e);
    CHECK(r.legal && has(r.introduced, "W201"));
    e.colour = "#101010";
    CHECK(has(tryEdit(d, s, e).introduced, "W204"));
    e.colour = "nonsense";
    CHECK(!tryEdit(d, s, e).legal);
    e.cue.speaker = "@sfx";
    e.colour = "green";
    CHECK(!tryEdit(d, s, e).legal);

    // Timing against itself and the neighbouring scenes.
    CHECK(has(tryEdit(d, s, edit("Cy", 3000, 3000)).introduced, "E101"));
    CHECK(has(tryEdit(d, s, edit("Cy", 500, 900), 800).introduced, "E102"));
    r = tryEdit(d, s, edit("Cy", 5000, 9000), 0, 8000);
    CHECK(!r.legal && r.introduced.size() == 1 && r.introduced[0].cue == 2);
    CHECK(tryEdit(d, s, edit("Cy", 5000, 8000), 0, 8000).legal);

    // Text that would break the file's structure.
    CHECK(!tryEdit(d, s, edit("A|bottom|x", 5000, 6000)).legal);
    CHECK(!tryEdit(d, s, edit("", 5000, 6000)).legal);
    CHECK(!tryEdit(d, s, edit("Cy", 5000, 6000, " \n ")).legal);
    CHECK(!tryEdit(d, s, edit("@other", 5000, 6000)).legal);
    r = tryEdit(d, s, edit("Cy\nscene", 5000, 6000, "a\\nb | c\n\n# d"));
    CHECK(r.legal && r.scene.cues[2].speaker == "Cy scene");
    std::string all;
    for (const auto& l : r.check.resolved.cues[2].lines) all += l + "/";
    CHECK(all == "a\\nb | c/# d/");

    // An existing problem elsewhere does not block an unrelated change.
    Document bad = document("scene\n00:00:01.000 --> 00:00:03.000 | Ann | nowhere | Hi\n");
    r = tryEdit(bad, bad.scenes[0], edit("Cy", 5000, 6000));
    CHECK(r.legal && r.introduced.empty() && r.check.report.hasErrors());
}

static void positions() {
    Document d = document("scene\n00:00:01.000 --> 00:00:03.000 | Ann | top | Hi\n");
    const Scene s = d.scenes[0];
    Edit e = edit("Cy", 5000, 6000, "Two words that wrap");
    e.position = CustomPosition{3300, 4400, 10, Centre};
    EditResult r = tryEdit(d, s, e);
    CHECK(r.legal && r.regionChange == RegionChange::Added && r.scene.cues[1].region == "custom-1");
    const PlacedCue& p = r.check.resolved.cues[1];
    CHECK(p.box.x == 3300 && p.box.y == 4400 && p.lines.size() == 2);
    CHECK(r.check.context.regions[p.region].name == "custom-1");

    // Editing it again updates its own region, and leaving it removes the region.
    Edit again = e;
    again.index = 1;
    again.ownRegion = "custom-1";
    again.position->x = 100;
    EditResult r2 = tryEdit(r.meta, r.scene, again);
    CHECK(r2.legal && r2.regionChange == RegionChange::Updated && r2.meta.regions.size() == 1);
    CHECK(r2.check.resolved.cues[1].box.x == 100 && has(r2.introduced, "W103"));
    again.position.reset();
    again.cue.region = "left";
    CHECK(tryEdit(r.meta, r.scene, again).meta.regions.empty());

    // Somewhere a default region already reaches needs no new one.
    Report unused;
    Context ctx = checkMetadata(d, unused);
    Rect at = *boxIn(ctx, ctx.regions[size_t(ctx.regionIndex("bottom"))], e.cue.text);
    e.position = CustomPosition{at.x, at.y, 45, Centre};
    r = tryEdit(d, s, e);
    CHECK(r.regionChange == RegionChange::Existing && r.scene.cues[1].region == "bottom" && r.meta.regions.empty());

    // The box always lands where it was put, whatever the text and picture shape.
    for (const char* aspect : {"16:9", "9:16", "4:3", "1:1"})
        for (const char* text : {"incomprehensible words", "字幕字幕字幕字幕", "a bb ccc dddd eeeee"})
            for (int columns = 2; columns < 20; ++columns)
                for (int align : {Left, Centre, Right}) {
                    Document a = document("scene\n", std::string("aspect: ") + aspect + "\n");
                    Edit x = edit("Cy", 0, 1000, text);
                    x.position = CustomPosition{1234, 1501, columns, align};
                    EditResult q = tryEdit(a, a.scenes[0], x);
                    if (q.introduced.size() && !q.legal) continue;   // too tall for the picture
                    Rect want = boxFor(q.check.context, text, columns);
                    const Rect& got = q.check.resolved.cues[0].box;
                    CHECK(got.w == want.w && got.h == want.h);
                    if (want.x + 1234 + want.w <= kFull && 1501 + want.h <= kFull && want.w >= 3 * q.check.context.cellWidth)
                        CHECK(got.x == 1234 && got.y == 1501);
                }
    Edit one = edit("Cy", 0, 1000, "A");
    one.position = CustomPosition{9900, 9900, 5, Centre};
    CHECK(tryEdit(d, s, one).legal);   // one letter in the very corner
}

static std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

static int comments(const std::string& text) {
    int n = 0;
    std::istringstream lines(text);
    for (std::string l; std::getline(lines, l);) {
        size_t i = l.find_first_not_of(" \t");
        n += i != l.npos && l[i] == '#';
    }
    return n;
}

static void workfile(const std::filesystem::path& examples) {
    const auto path = std::filesystem::temp_directory_path() / "pc2-core-test.pc2work";
    for (const auto& entry : std::filesystem::directory_iterator(examples)) {
        if (entry.path().extension() != ".pc2") continue;
        const Compiled original = compile(slurp(entry.path()));
        WorkFile w;
        w.create(path, original.doc, {{"video", "C:\\a%0A b\n=c.mp4"}});
        CHECK(compile(w.source()).data == original.data);
        for (size_t i = 0; i < w.scenes().size(); ++i) {   // rewriting a scene changes nothing
            Scene s = w.readScene(int(i));
            CHECK(s.cues.size() == original.doc.scenes[i].cues.size());
            w.replace(int(i), 1, {s});
        }
        w.setMeta(w.meta());
        CHECK(compile(w.source()).data == original.data);
        CHECK(w.source().find("pc2studio") == std::string::npos);
        // Every comment survives.
        CHECK(comments(slurp(entry.path())) == comments(w.source()));

        WorkFile r;
        r.recover(path);
        CHECK(r.info().at("video") == "C:\\a%0A b\n=c.mp4" && r.source() == w.source());
        CHECK(WorkFile::peekInfo(path) == r.info());
    }
    WorkFile w;
    w.create(path, document("scene A\n00:00:01.000 --> 00:00:02.000 | Ann | top | 1\nscene B\nscene C\n"));
    Scene x = w.readScene(0);
    x.name = "X";
    w.replace(1, 0, {x, x});
    CHECK(w.scenes().size() == 5 && w.scenes()[1].name == "X" && w.scenes()[4].name == "C");
    w.replace(1, 1, {});
    CHECK(w.scenes().size() == 4 && w.readScene(3).name == "C" && w.scenes()[1].start == 1000);
    w.transform(w.meta(), [](Scene& s) { for (Cue& c : s.cues) c.speaker = "Zed"; });
    CHECK(w.scenes()[0].speakers.count("Zed") && w.readScene(1).cues[0].speaker == "Zed");
    std::filesystem::remove(path);
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    CHECK(parseTime("100:59:59.999") == Ms(363599999) && !parseTime("1:00:00.000") && formatTime(363599999) == "100:59:59.999");
    CHECK(formatPercent(1250) == "12.5%" && formatPercent(105) == "1.05%" && formatPercent(3000) == "30%");
    edits();
    positions();
    workfile(argv[1]);
    std::printf(failures ? "%d failures\n" : "all core tests passed\n", failures);
    return failures != 0;
}
