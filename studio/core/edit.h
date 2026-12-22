// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// Trying out one change to a subtitle, in the context of its scene, before it is kept.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "pc2.h"

namespace pc2 {

struct CustomPosition {
    int x = 0, y = 0;        // top left of the box, in units
    int columns = 45;        // wrap the text at this many cells
    int align = Centre;
};

struct Edit {
    int index = -1;                          // which subtitle in the scene; -1 adds one
    Cue cue;
    std::optional<std::string> colour;       // colour for this speaker in this scene (SPEC 6.5)
    std::optional<CustomPosition> position;  // instead of cue.region
    std::string ownRegion;                   // an automatic region that only this subtitle uses
};

enum class RegionChange { None, Existing, Added, Updated };

struct EditResult {
    Document meta;                           // with any region added, updated or removed
    Scene scene;                             // not sorted yet: indexes match `check`
    int cue = -1;                            // the edited subtitle's index in `scene`
    SceneCheck check;
    std::vector<Diagnostic> introduced;      // what this change is responsible for
    RegionChange regionChange = RegionChange::None;
    bool legal = false;                      // no errors introduced
};

EditResult tryEdit(const Document& meta, const Scene& scene, const Edit& edit,
                   Ms previousEnd = -1, Ms nextStart = -1);

// Size of the box that `display` needs when wrapped at `columns`.
Rect boxFor(const Context& ctx, std::string_view display, int columns);

bool isAutomaticRegion(const std::string& name);   // "custom-1", "custom-2"...

}  // namespace pc2
