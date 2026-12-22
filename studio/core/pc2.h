// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// PC2 1.0 compiler (see SPEC.md). Standard library only.
//
// A Document is what the author wrote. A Context is the metadata after checking,
// ready for layout. A ResolvedScene is one scene after colours (SPEC 8) and
// placement (SPEC 7). Both of those depend on nothing outside the scene, which is
// why checkScene() can check one change exactly without the rest of the file.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pc2 {

using Ms = int64_t;

constexpr int kFull = 10000;   // 100.00 %
constexpr int kSafeMin = 500, kSafeMax = 9500;
constexpr uint32_t kSoundColour = 0xC0C0C0;

struct Diagnostic {
    std::string code;        // "E101", "W201"...
    int line = 0;
    std::string message;
    bool dropped = false;    // the line could not be kept in the Document
    int cue = -1;            // index into Scene::cues when known
    bool isError() const { return code[0] == 'E'; }
};

struct Report {
    std::vector<Diagnostic> items;
    void add(const char* code, int line, std::string message, int cue = -1);
    void drop(const char* code, int line, std::string message);
    bool hasErrors() const;
    void sort();
};

// ---- what the author wrote ----------------------------------------------------

using Comments = std::vector<std::string>;   // comment lines written just above something

struct Prop {
    std::string key, value;
    bool ignored = false;    // unknown key, W001
    int line = 0;
    Comments lead;
};

struct Block {               // a character or a region
    std::string name;
    std::vector<Prop> props;
    int line = 0;
    Comments lead;
    const Prop* find(std::string_view key) const;
};

struct Cue {
    Ms start = 0, stop = 0;
    std::string speaker, region, text;   // text has real newlines and no added [] or notes
    int line = 0;
    Comments lead;
};

struct SceneColour {
    std::string name, value;
    int line = 0;
    Comments lead;
};

struct Scene {
    std::string name;
    std::vector<SceneColour> colours;
    std::vector<Cue> cues;
    int line = 0;
    Comments lead;
};

struct Document {
    Comments head;           // comments before [metadata]
    std::vector<Prop> meta;
    std::vector<Block> characters, regions;
    Comments metaTail;       // comments after the last metadata entry
    std::vector<Scene> scenes;
    Comments tail;
    const Prop* find(std::string_view key) const;
    const Block* character(std::string_view name) const;
    const Block* region(std::string_view name) const;
};

// ---- checked metadata ------------------------------------------------------------

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};
bool intersects(const Rect& a, const Rect& b);

enum Align { Left, Centre, Right };
enum Anchor { Top, Middle, Bottom };

struct RegionInfo {
    std::string name;
    Rect box;
    int align = Centre, anchor = Bottom;
    bool isDefault = false;
};

struct Context {
    int aspectW = 16, aspectH = 9;
    int lineHeight = 540, cellWidth = 152;
    std::vector<uint32_t> palette;
    std::vector<RegionInfo> regions;     // defaults first
    std::map<std::string, std::optional<uint32_t>> characters;
    int regionIndex(std::string_view name) const;
    int columns(const RegionInfo& r) const { return r.box.w / cellWidth - 1; }
};

struct PlacedCue {
    int source = 0;          // index into Scene::cues
    Ms start = 0, stop = 0;
    std::string speaker;
    int kind = 0;            // 0 speech, 1 sound effect, 2 music
    int region = -1;         // index into Context::regions; -1 if it could not be placed
    uint32_t colour = 0xFFFFFF;
    Rect box;
    std::vector<std::string> lines;
    int align = Centre;
};

struct ResolvedScene {
    std::string name;
    Ms start = 0, end = 0;
    std::vector<PlacedCue> cues;                 // in placement order
    std::map<std::string, uint32_t> colours;     // speaker -> colour for this scene
};

// ---- the compiler ------------------------------------------------------------------

Document parse(std::string_view data, Report& report);
Context checkMetadata(const Document& doc, Report& report);
ResolvedScene resolveScene(const Context& ctx, const Scene& scene, Report& report);
std::string encode(const Document& doc, const Context& ctx, const std::vector<ResolvedScene>& scenes);

struct Compiled {
    std::optional<std::string> data;     // absent if there are errors
    Report report;
    Document doc;
};
Compiled compile(std::string_view source);

// ---- checking one change (used by the editor) ----------------------------------------

struct SceneCheck {
    Report report;
    Context context;
    ResolvedScene resolved;
};
// previousEnd and nextStart are the neighbouring scenes' times (-1 if none), for E102.
SceneCheck checkScene(const Document& meta, const Scene& scene, Ms previousEnd = -1, Ms nextStart = -1);

// Everything in `after` that `before` did not already have, plus everything about
// cue `changed`. Cue indexes must mean the same thing in both.
std::vector<Diagnostic> introduced(const Report& before, const Report& after, int changed);

// ---- writing source ---------------------------------------------------------------------

std::string writeMetadata(const Document& doc);      // header line up to and including [subtitles]
std::string writeScene(const Scene& scene);
std::string writeDocument(const Document& doc);
void sortCues(Scene& scene);
Scene parseScene(std::string_view source);           // one scene's text, as from writeScene

// ---- helpers -----------------------------------------------------------------------------

struct NamedColour { const char* name; uint32_t value; };
extern const std::vector<NamedColour> kColours;      // also the default palette
extern const std::vector<RegionInfo> kDefaultRegions;
const std::vector<std::string>& fileKeys();

std::optional<uint32_t> parseColour(std::string_view text);
std::string colourHex(uint32_t colour);
std::string colourName(uint32_t colour);             // its name if it has one, otherwise hex
double contrastWithBlack(uint32_t colour);
std::string formatTime(Ms t);
std::optional<Ms> parseTime(std::string_view text);
std::string formatPercent(int units);

// Makes typed text safe to store: NFC, no control characters, spaces tidied.
std::string cleanLine(std::string_view text);
std::string cleanText(std::string_view text);        // multi-line; empty lines removed
std::string speakerProblem(const std::string& name); // "" if it can be used in a subtitle
bool isRegionName(std::string_view name);
bool isKey(std::string_view key);
int soundKind(std::string_view speaker);             // 0 if not a sound
std::string displayText(const Cue& cue);             // with [] or notes added

struct Wrapped { std::vector<std::string> lines; bool broken = false; int widest = 0; };
Wrapped wrap(std::string_view text, int limit);

// Where text would go in an empty region; nullopt if it does not fit.
std::optional<Rect> boxIn(const Context& ctx, const RegionInfo& region, std::string_view display);

// A region that puts `display` at `box` (whose size came from boxIn).
RegionInfo regionForBox(const Context& ctx, const Rect& box, int align);
Block regionBlock(const RegionInfo& region);

}  // namespace pc2
