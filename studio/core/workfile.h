// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// The temporary file behind an editing session. It is ordinary PC2 source with a
// few "# pc2studio" comment lines at the top. Every change rewrites it atomically,
// so a crash loses nothing. Only the metadata and an index of scenes stay in
// memory; scenes are read back one at a time.
#pragma once
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "pc2.h"

namespace pc2 {

class WorkFile {
public:
    struct SceneRef {
        std::string name;
        Ms start = -1, end = -1;             // -1 while the scene is empty
        int cues = 0;
        std::set<std::string> speakers, regions;
        uint64_t offset = 0, length = 0;
    };
    using Info = std::map<std::string, std::string>;   // e.g. which video this belongs to

    // Both throw std::runtime_error if the file cannot be written or read.
    void create(const std::filesystem::path& path, Document doc, Info info = {});
    void recover(const std::filesystem::path& path);
    static Info peekInfo(const std::filesystem::path& path);

    const std::filesystem::path& path() const { return path_; }
    const Document& meta() const { return meta_; }     // its scenes are always empty
    const std::vector<SceneRef>& scenes() const { return scenes_; }
    const Info& info() const { return info_; }

    Scene readScene(int index) const;
    std::string source() const;                        // what Save writes

    void setMeta(Document meta);
    void setInfo(Info info);
    // Replaces `count` scenes; with `meta`, updates the metadata in the same step.
    void replace(int first, int count, const std::vector<Scene>& with, const Document* meta = nullptr);
    // Rewrites metadata and every scene in one step, for renames.
    void transform(Document meta, const std::function<void(Scene&)>& change);

private:
    struct Part { SceneRef ref; std::string text; bool copy = false; };
    void write(Document meta, Info info, std::vector<Part> parts);
    static Part part(const Scene& scene);

    std::filesystem::path path_;
    Document meta_;
    Info info_;
    std::vector<SceneRef> scenes_;
};

}  // namespace pc2
