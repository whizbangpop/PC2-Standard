// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "edit.h"

#include <algorithm>

namespace pc2 {
namespace {

const std::string kAutomatic = "custom-";

// Uses a region that already puts the text exactly here, or makes one.
void placeAt(EditResult& r, const Context& ctx, const CustomPosition& pos, const std::string& own, Cue& cue) {
    const std::string display = displayText(cue);
    Rect box = boxFor(ctx, display, pos.columns);
    box.x = std::clamp(pos.x, 0, std::max(0, kFull - box.w));
    box.y = std::clamp(pos.y, 0, std::max(0, kFull - box.h));
    for (const RegionInfo& region : ctx.regions) {
        if (region.name == own || region.align != pos.align) continue;
        auto there = boxIn(ctx, region, display);
        if (there && *there == box) {
            cue.region = region.name;
            r.regionChange = RegionChange::Existing;
            return;
        }
    }
    RegionInfo made = regionForBox(ctx, box, pos.align);
    made.name = own;
    if (own.empty()) {
        int n = 1;
        while (r.meta.region(kAutomatic + std::to_string(n))) ++n;
        made.name = kAutomatic + std::to_string(n);
    }
    cue.region = made.name;
    for (Block& b : r.meta.regions) {
        if (b.name != made.name) continue;
        Block next = regionBlock(made);
        next.lead = b.lead;
        for (const Prop& p : b.props)   // keep a description and custom details
            if (!next.find(p.key)) next.props.push_back(p);
        r.regionChange = next.props.size() == b.props.size()
                                 && std::equal(next.props.begin(), next.props.end(), b.props.begin(),
                                               [](const Prop& x, const Prop& y) { return x.value == y.value; })
                             ? RegionChange::Existing : RegionChange::Updated;
        b = next;
        return;
    }
    r.meta.regions.push_back(regionBlock(made));
    r.regionChange = RegionChange::Added;
}

}  // namespace

Rect boxFor(const Context& ctx, std::string_view display, int columns) {
    Wrapped w = wrap(display, std::max(1, columns));
    return {0, 0, (w.widest + 1) * ctx.cellWidth, int(w.lines.size()) * ctx.lineHeight};
}

bool isAutomaticRegion(const std::string& name) {
    return name.compare(0, kAutomatic.size(), kAutomatic) == 0 && name.size() > kAutomatic.size()
           && std::all_of(name.begin() + kAutomatic.size(), name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

EditResult tryEdit(const Document& meta, const Scene& scene, const Edit& edit, Ms previousEnd, Ms nextStart) {
    EditResult r;
    r.meta = meta;
    r.scene = scene;
    Cue cue = edit.cue;
    cue.speaker = cleanLine(cue.speaker);
    cue.text = cleanText(cue.text);
    if (edit.index >= 0) cue.lead = scene.cues[size_t(edit.index)].lead;

    // These cannot be written to a source line at all.
    std::string problem = speakerProblem(cue.speaker);
    if (problem.empty() && cue.text.empty()) problem = "Enter the subtitle text.";
    if (!problem.empty()) {
        r.check = checkScene(meta, scene, previousEnd, nextStart);
        r.introduced.push_back({"E006", 0, problem});
        return r;
    }

    const SceneCheck before = checkScene(meta, scene, previousEnd, nextStart);
    if (edit.position) placeAt(r, before.context, *edit.position, edit.ownRegion, cue);
    if (!edit.ownRegion.empty() && cue.region != edit.ownRegion) {
        auto& all = r.meta.regions;
        all.erase(std::remove_if(all.begin(), all.end(), [&](const Block& b) { return b.name == edit.ownRegion; }),
                  all.end());
    }

    auto& colours = r.scene.colours;
    auto set = std::find_if(colours.begin(), colours.end(), [&](const SceneColour& c) { return c.name == cue.speaker; });
    if (!edit.colour) {
        if (set != colours.end()) colours.erase(set);
    } else if (set != colours.end()) {
        set->value = *edit.colour;
    } else {
        colours.push_back({cue.speaker, *edit.colour, 0, {}});
    }

    if (edit.index < 0) {
        r.cue = int(r.scene.cues.size());
        r.scene.cues.push_back(cue);
    } else {
        r.cue = edit.index;
        r.scene.cues[size_t(edit.index)] = cue;
    }
    r.check = checkScene(r.meta, r.scene, previousEnd, nextStart);
    r.introduced = introduced(before.report, r.check.report, r.cue);
    r.legal = std::none_of(r.introduced.begin(), r.introduced.end(), [](const Diagnostic& d) { return d.isError(); });
    return r;
}

}  // namespace pc2
