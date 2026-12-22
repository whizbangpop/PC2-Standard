// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "workfile.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace pc2 {
namespace {

const std::string kInfo = "# pc2studio ";

std::string encodeInfo(const std::string& v) {
    std::string out;
    for (char c : v) {
        if (c == '%') out += "%25";
        else if (c == '\n') out += "%0A";
        else if (c == '\r') out += "%0D";
        else out += c;
    }
    return out;
}

std::string decodeInfo(std::string v) {
    static const std::pair<const char*, const char*> codes[] = {{"%0A", "\n"}, {"%0D", "\r"}, {"%25", "%"}};
    for (auto [code, c] : codes)
        for (size_t i = 0; (i = v.find(code, i)) != v.npos; ++i) v.replace(i, 3, c);
    return v;
}

bool readInfo(const std::string& line, WorkFile::Info& info) {
    if (line.compare(0, kInfo.size(), kInfo) != 0) return false;
    size_t eq = line.find('=');
    if (eq != line.npos) info[line.substr(kInfo.size(), eq - kInfo.size())] = decodeInfo(line.substr(eq + 1));
    return true;
}

std::string readAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read the working file.");
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

}  // namespace

WorkFile::Part WorkFile::part(const Scene& scene) {
    Part p;
    p.ref.name = scene.name;
    p.ref.cues = int(scene.cues.size());
    for (const Cue& c : scene.cues) {
        p.ref.start = p.ref.start < 0 ? c.start : std::min(p.ref.start, c.start);
        p.ref.end = std::max(p.ref.end, c.stop);
        p.ref.speakers.insert(c.speaker);
        p.ref.regions.insert(c.region);
    }
    p.text = writeScene(scene);
    return p;
}

void WorkFile::write(Document meta, Info info, std::vector<Part> parts) {
    std::filesystem::path next = path_;
    next += ".new";
    {
        std::ifstream old;
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        std::string head = "PC2 1.0\n";
        for (const auto& [k, v] : info) head += kInfo + k + "=" + encodeInfo(v) + "\n";
        head += "\n" + writeMetadata(meta);
        out << head;
        uint64_t at = head.size();
        for (Part& p : parts) {
            if (p.copy) {   // unchanged: copied from the old file, not kept in memory
                if (!old.is_open()) old.open(path_, std::ios::binary);
                p.text.resize(size_t(p.ref.length));
                old.seekg(std::streamoff(p.ref.offset));
                if (!old.read(p.text.data(), std::streamsize(p.text.size())))
                    throw std::runtime_error("Cannot read the working file.");
            }
            out << p.text;
            p.ref.offset = at;
            p.ref.length = p.text.size();
            at += p.text.size();
            std::string().swap(p.text);
        }
        if (!meta.tail.empty()) {
            out << "\n";
            for (const std::string& c : meta.tail) out << c << "\n";
        }
        out.close();
        if (!out) throw std::runtime_error("Cannot write the working file. The disk may be full.");
    }
    std::filesystem::rename(next, path_);
    meta_ = std::move(meta);
    info_ = std::move(info);
    scenes_.clear();
    for (Part& p : parts) scenes_.push_back(std::move(p.ref));
}

void WorkFile::create(const std::filesystem::path& path, Document doc, Info info) {
    path_ = path;
    std::vector<Part> parts;
    for (const Scene& s : doc.scenes) parts.push_back(part(s));
    doc.scenes.clear();
    write(std::move(doc), std::move(info), std::move(parts));
}

void WorkFile::recover(const std::filesystem::path& path) {
    const std::string text = readAll(path);
    Report report;
    Document doc = parse(text, report);
    for (const Diagnostic& d : report.items)
        if (d.dropped) throw std::runtime_error("The working file is damaged: " + d.message);
    Info info;
    auto& head = doc.head;
    head.erase(std::remove_if(head.begin(), head.end(), [&](const std::string& c) { return readInfo(c, info); }),
               head.end());
    create(path, std::move(doc), std::move(info));
}

WorkFile::Info WorkFile::peekInfo(const std::filesystem::path& path) {
    Info info;
    std::ifstream in(path, std::ios::binary);
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line) && readInfo(line, info)) {}
    return info;
}

Scene WorkFile::readScene(int index) const {
    const SceneRef& ref = scenes_.at(size_t(index));
    std::ifstream in(path_, std::ios::binary);
    std::string text(size_t(ref.length), '\0');
    in.seekg(std::streamoff(ref.offset));
    if (!in.read(text.data(), std::streamsize(text.size())))
        throw std::runtime_error("Cannot read the working file.");
    return parseScene(text);
}

std::string WorkFile::source() const {
    std::istringstream in(readAll(path_));
    std::string line, out;
    Info ignored;
    bool top = true;
    while (std::getline(in, line)) {
        if (top && readInfo(line, ignored)) continue;
        if (line == "[metadata]") top = false;
        out += line + "\n";
    }
    return out;
}

void WorkFile::setMeta(Document meta) {
    meta.scenes.clear();
    std::vector<Part> parts;
    for (const SceneRef& r : scenes_) parts.push_back({r, {}, true});
    write(std::move(meta), info_, std::move(parts));
}

void WorkFile::setInfo(Info info) {
    std::vector<Part> parts;
    for (const SceneRef& r : scenes_) parts.push_back({r, {}, true});
    write(meta_, std::move(info), std::move(parts));
}

void WorkFile::replace(int first, int count, const std::vector<Scene>& with, const Document* meta) {
    std::vector<Part> parts;
    for (int i = 0; i <= int(scenes_.size()); ++i) {
        if (i == first) for (const Scene& s : with) parts.push_back(part(s));
        if (i < int(scenes_.size()) && (i < first || i >= first + count)) parts.push_back({scenes_[i], {}, true});
    }
    Document next = meta ? *meta : meta_;
    next.scenes.clear();
    write(std::move(next), info_, std::move(parts));
}

void WorkFile::transform(Document meta, const std::function<void(Scene&)>& change) {
    meta.scenes.clear();
    std::vector<Part> parts;
    for (int i = 0; i < int(scenes_.size()); ++i) {
        Scene s = readScene(i);
        change(s);
        parts.push_back(part(s));
    }
    write(std::move(meta), info_, std::move(parts));
}

}  // namespace pc2
