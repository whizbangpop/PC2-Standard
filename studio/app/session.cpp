// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "session.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <numeric>

using namespace pc2;

namespace {

QString workFolder() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/working";
    QDir().mkpath(dir);
    return dir;
}

QString messageOf(const std::exception& e) { return QString::fromUtf8(e.what()); }

Document emptyDocument() {
    Document d;
    QString language = QLocale::system().bcp47Name();
    if (language.size() < 2 || language == "C") language = "en";
    Prop p;
    p.key = "language";
    p.value = language.toStdString();
    d.meta.push_back(p);
    return d;
}

}  // namespace

Session::Session(QObject* parent) : QObject(parent) {
    connect(&player, &Player::positionChanged, this, &Session::followTime);
    connect(&player, &Player::opened, this, &Session::pictureKnown);
}

Session::~Session() {
    player.disconnect(this);
    release();
}

QString Session::workPath() const { return QString::fromStdU16String(work_.path().u16string()); }

// ---- the working file --------------------------------------------------------------

QString Session::claim(QString& path) {
    if (path.isEmpty())
        path = workFolder() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".pc2work";
    auto lock = std::make_unique<QLockFile>(path + ".lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock(0)) return "The working file is in use by another copy of PC2 Studio, or its folder is read-only.";
    release();
    lock_ = std::move(lock);
    return {};
}

void Session::release() {   // the work is saved or was given up: its temporary file goes too
    if (!lock_) return;
    QFile::remove(workPath());
    lock_->unlock();
    lock_.reset();
}

WorkFile::Info Session::info() const {
    return {{"modified", modified_ ? "1" : "0"},
            {"subtitles", subtitlePath_.toStdString()},
            {"video", videoPath_.toStdString()}};
}

bool Session::change(const std::function<void()>& write) {
    try {
        write();
        return true;
    } catch (const std::exception& e) {
        emit failed("The change could not be stored in the working file.\n" + messageOf(e));
        return false;
    }
}

bool Session::mutate(const std::function<void()>& write) {
    setModified(true);   // first, so that a crash in between cannot make the file look saved
    return change(write);
}

void Session::adopt() {
    current_ = -1;
    load(scenes().empty() ? -1 : 0);
    emit stateChanged();
    emit metaChanged();
    emit scenesChanged();
    emit sceneChanged();
    player.seek(scenes().empty() ? 0 : std::max<Ms>(0, scenes()[0].start));
}

QString Session::startNew() {
    QString path;
    if (QString e = claim(path); !e.isEmpty()) return e;
    subtitlePath_.clear();
    videoPath_.clear();
    modified_ = false;
    player.close();
    try {
        work_.create(fsPath(path), emptyDocument(), info());
    } catch (const std::exception& e) {
        return messageOf(e);
    }
    adopt();
    return {};
}

QString Session::openSubtitles(const QString& file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return "Cannot open the file: " + f.errorString();
    const QByteArray data = f.readAll();
    Report report;
    Document doc = parse({data.constData(), size_t(data.size())}, report);
    QString problems;
    int count = 0;
    for (const Diagnostic& d : report.items)
        if (d.dropped && ++count <= 10) problems += QString("\nLine %1: %2 %3").arg(d.line).arg(qs(d.code), qs(d.message));
    if (count) {
        // Opening it anyway would lose these lines the next time it is saved.
        return QString("This file has %1 line(s) that cannot be understood. Correct them in a text editor first.\n%2")
            .arg(count).arg(problems);
    }
    QString path;
    if (QString e = claim(path); !e.isEmpty()) return e;
    subtitlePath_ = file;
    modified_ = false;
    try {
        work_.create(fsPath(path), std::move(doc), info());
    } catch (const std::exception& e) {
        return messageOf(e);
    }
    adopt();
    return {};
}

QString Session::recover(const QString& workPath) {
    QString path = workPath;
    if (QString e = claim(path); !e.isEmpty()) return e;
    try {
        work_.recover(fsPath(path));
    } catch (const std::exception& e) {
        lock_.reset();   // keep the damaged file
        return messageOf(e);
    }
    auto value = [&](const char* key) {
        auto it = work_.info().find(key);
        return it == work_.info().end() ? QString() : qs(it->second);
    };
    subtitlePath_ = value("subtitles");
    modified_ = value("modified") != "0";
    const QString video = value("video");
    adopt();
    if (QFile::exists(video)) openVideo(video);
    return {};
}

QList<Session::Leftover> Session::leftovers() {
    QList<Leftover> out;
    QDir dir(workFolder());
    for (const QFileInfo& f : dir.entryInfoList({"*.pc2work"}, QDir::Files, QDir::Time)) {
        QLockFile lock(f.filePath() + ".lock");
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0)) continue;   // another window is using it
        auto info = WorkFile::peekInfo(fsPath(f.filePath()));
        if (info["modified"] == "0") {
            QFile::remove(f.filePath());  // nothing in it that is not already saved
            continue;
        }
        QString name = QFileInfo(qs(info["subtitles"].empty() ? info["video"] : info["subtitles"])).fileName();
        out.append({f.filePath(), QString("%1, last changed %2").arg(name.isEmpty() ? "Untitled" : name,
                    QLocale().toString(f.lastModified(), QLocale::ShortFormat))});
    }
    return out;
}

void Session::discard(const QString& workPath) { QFile::remove(workPath); }

QString Session::save(const QString& path) {
    try {
        const std::string text = work_.source();
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(text.data(), qint64(text.size())) != qint64(text.size()) || !f.commit())
            return "Cannot write " + QDir::toNativeSeparators(path) + ": " + f.errorString();
    } catch (const std::exception& e) {
        return messageOf(e);
    }
    subtitlePath_ = path;
    modified_ = false;
    change([&] { work_.setInfo(info()); });
    emit stateChanged();
    return {};
}

void Session::setModified(bool on) {
    if (modified_ == on) return;
    modified_ = on;
    change([&] { work_.setInfo(info()); });
    emit stateChanged();
}

// ---- video ----------------------------------------------------------------------------

void Session::openVideo(const QString& path) {
    videoPath_ = path;
    change([&] { work_.setInfo(info()); });
    player.open(path);
    emit stateChanged();
}

void Session::pictureKnown(QSize size) {
    // A new file takes the video's shape. An existing one is left alone.
    if (!scenes().empty() || meta().find("aspect") || size.isEmpty()) return;
    const int g = std::gcd(size.width(), size.height());
    const int w = size.width() / g, h = size.height() / g;
    if (w * 9 == h * 16 || w > 9999 || h > 9999 || w > h * 4 || h > w * 4) return;
    Document d = meta();
    Prop p;
    p.key = "aspect";
    p.value = std::to_string(w) + ":" + std::to_string(h);
    d.meta.push_back(p);
    if (!change([&] { work_.setMeta(d); })) return;
    load(current_);
    emit metaChanged();
    emit sceneChanged();
}

// ---- scenes ----------------------------------------------------------------------------

Ms Session::previousEnd(int scene) const {
    Ms end = -1;
    for (int i = 0; i < scene && i < int(scenes().size()); ++i) end = std::max(end, scenes()[i].end);
    return end;
}

Ms Session::nextStart(int scene) const {
    for (int i = scene + 1; i < int(scenes().size()); ++i) if (scenes()[i].start >= 0) return scenes()[i].start;
    return -1;
}

void Session::load(int index) {
    Scene next;
    if (index >= 0 && !change([&] { next = work_.readScene(index); })) return;
    current_ = index;
    scene_ = std::move(next);
    check_ = checkScene(meta(), scene_, previousEnd(index), nextStart(index));
    Ms end = 0;
    for (const auto& s : scenes()) end = std::max(end, s.end);
    player.setFallbackDuration(end);
}

void Session::selectScene(int index, bool seek) {
    if (index < 0 || index >= int(scenes().size())) return;
    if (index != current_) {
        load(index);
        emit scenesChanged();
        emit sceneChanged();
    }
    if (!seek) return;
    const Ms t = player.position(), start = scenes()[index].start;
    if (start >= 0) {
        if (t < start || t >= scenes()[index].end) player.seek(start);
    } else if (t < previousEnd(index) || (nextStart(index) >= 0 && t >= nextStart(index))) {
        player.seek(std::max<Ms>(0, previousEnd(index)));
    }
}

void Session::followTime(qint64 t) {
    if (!following_ || scenes().empty()) return;
    // Stay in the current scene for as long as this time could belong to it.
    const Ms next = nextStart(current_);
    if (current_ >= 0 && t >= previousEnd(current_) && (next < 0 || t < next)) return;
    int at = 0;
    for (int i = 0; i < int(scenes().size()); ++i)
        if (scenes()[i].start >= 0 && scenes()[i].start <= t) at = i;
    if (at != current_) selectScene(at, false);
}

int Session::cuesAcross(Ms at) const {
    return int(std::count_if(scene_.cues.begin(), scene_.cues.end(),
                             [&](const Cue& c) { return c.start < at && c.stop > at; }));
}

void Session::addScene(Ms at, const std::string& name, bool endCuesAtCut) {
    Scene fresh;
    fresh.name = cleanLine(name);
    if (current_ < 0) {
        if (!mutate([&] { work_.replace(0, 0, {fresh}); })) return;
        load(0);
    } else if (at <= scenes()[current_].start) {
        // Before anything in this scene: the new one goes in front.
        const int i = current_;
        if (!mutate([&] { work_.replace(i, 0, {fresh}); })) return;
        load(i);
    } else {
        // Subtitles from here on belong to the new scene. So do chosen colours, which
        // would otherwise change for them.
        Scene first = scene_;
        first.cues.clear();
        for (Cue c : scene_.cues) {
            if (c.start >= at) {
                fresh.cues.push_back(c);
            } else {
                if (endCuesAtCut && c.stop > at) c.stop = at;
                first.cues.push_back(c);
            }
        }
        if (!fresh.cues.empty())
            for (SceneColour c : scene_.colours) {
                c.lead.clear();
                fresh.colours.push_back(c);
            }
        const int i = current_;
        if (!mutate([&] { work_.replace(i, 1, {first, fresh}); })) return;
        load(i + 1);
    }
    emit scenesChanged();
    emit sceneChanged();
}

void Session::renameScene(const std::string& name) {
    if (current_ < 0) return;
    Scene s = scene_;
    s.name = cleanLine(name);
    if (!mutate([&] { work_.replace(current_, 1, {s}); })) return;
    scene_ = s;
    emit scenesChanged();
}

void Session::deleteScene() {
    if (current_ < 0 || !mutate([&] { work_.replace(current_, 1, {}); })) return;
    load(std::min(current_, int(scenes().size()) - 1));
    emit scenesChanged();
    emit sceneChanged();
}

// ---- subtitles --------------------------------------------------------------------------

QStringList Session::speakers() const {
    std::set<std::string> names;
    for (const auto& s : scenes()) names.insert(s.speakers.begin(), s.speakers.end());
    QStringList out;
    for (const std::string& n : names)
        if (!meta().character(n) && speakerProblem(n).empty() && !soundKind(n)) out << qs(n);
    return out;
}

int Session::regionUses(const std::string& name) const {
    return int(std::count_if(scenes().begin(), scenes().end(), [&](const auto& s) { return s.regions.count(name); }));
}

bool Session::isOwnRegion(int cue) const {
    const std::string& name = scene_.cues.at(size_t(cue)).region;
    return isAutomaticRegion(name) && regionUses(name) == 1
           && std::count_if(scene_.cues.begin(), scene_.cues.end(), [&](const Cue& c) { return c.region == name; }) == 1;
}

EditResult Session::tryEdit(const Edit& edit) const {
    return pc2::tryEdit(meta(), scene_, edit, previousEnd(current_), nextStart(current_));
}

int Session::commit(const EditResult& result) {
    Scene s = result.scene;
    constexpr int mark = -7;   // finds the subtitle again after sorting
    s.cues[size_t(result.cue)].line = mark;
    sortCues(s);
    int index = 0;
    while (s.cues[size_t(index)].line != mark) ++index;
    const bool regions = result.regionChange != RegionChange::None || result.meta.regions.size() != meta().regions.size();
    const int at = current_ < 0 ? 0 : current_, count = current_ < 0 ? 0 : 1;
    if (!mutate([&] { work_.replace(at, count, {s}, &result.meta); })) return -1;
    load(at);
    if (regions) emit metaChanged();
    emit scenesChanged();
    emit sceneChanged();
    return index;
}

void Session::deleteCue(int index) {
    Document d = meta();
    if (isOwnRegion(index)) {
        const std::string name = scene_.cues[size_t(index)].region;
        d.regions.erase(std::remove_if(d.regions.begin(), d.regions.end(), [&](const Block& b) { return b.name == name; }),
                        d.regions.end());
    }
    const bool regions = d.regions.size() != meta().regions.size();
    Scene s = scene_;
    s.cues.erase(s.cues.begin() + index);
    if (!mutate([&] { work_.replace(current_, 1, {s}, &d); })) return;
    load(current_);
    if (regions) emit metaChanged();
    emit scenesChanged();
    emit sceneChanged();
}

// ---- metadata -----------------------------------------------------------------------------

void Session::setMeta(const Document& next) {
    if (!mutate([&] { work_.setMeta(next); })) return;
    load(current_);
    emit metaChanged();
    emit sceneChanged();
}

void Session::renameCharacter(const std::string& from, const std::string& to) {
    Document d = meta();
    for (Block& b : d.characters) if (b.name == from) b.name = to;
    if (!mutate([&] {
            work_.transform(d, [&](Scene& s) {
                for (Cue& c : s.cues) if (c.speaker == from) c.speaker = to;
                for (SceneColour& c : s.colours) if (c.name == from) c.name = to;
            });
        })) return;
    load(current_);
    emit metaChanged();
    emit sceneChanged();
}

void Session::renameRegion(const std::string& from, const std::string& to) {
    Document d = meta();
    for (Block& b : d.regions) if (b.name == from) b.name = to;
    if (!mutate([&] {
            work_.transform(d, [&](Scene& s) { for (Cue& c : s.cues) if (c.region == from) c.region = to; });
        })) return;
    load(current_);
    emit metaChanged();
    emit sceneChanged();
}
