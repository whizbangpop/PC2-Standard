// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QLockFile>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

#include "edit.h"
#include "player.h"
#include "workfile.h"

inline QString qs(const std::string& s) { return QString::fromStdString(s); }
inline std::filesystem::path fsPath(const QString& s) { return std::filesystem::path(s.toStdU16String()); }

// What is being worked on: the working file on disk, the current scene in memory
// and the player. The .pc2 file itself is only written by save().
class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject* parent = nullptr);
    ~Session() override;

    Player player;

    // Each returns "" or a message for the user.
    QString startNew();
    QString openSubtitles(const QString& path);
    QString recover(const QString& workPath);
    QString save(const QString& path);
    void openVideo(const QString& path);

    struct Leftover { QString path, title; };
    static QList<Leftover> leftovers();            // from sessions that did not close properly
    static void discard(const QString& workPath);

    const pc2::Document& meta() const { return work_.meta(); }
    const std::vector<pc2::WorkFile::SceneRef>& scenes() const { return work_.scenes(); }
    const pc2::Context& context() const { return check_.context; }
    int current() const { return current_; }
    const pc2::Scene& scene() const { return scene_; }          // the current scene
    const pc2::SceneCheck& check() const { return check_; }     // and its checks
    std::string source() const { return work_.source(); }
    QString workPath() const;

    bool isModified() const { return modified_; }
    QString subtitlePath() const { return subtitlePath_; }
    QString videoPath() const { return videoPath_; }
    QStringList speakers() const;                  // used but not declared
    int regionUses(const std::string& name) const; // scenes using it
    bool isOwnRegion(int cue) const;               // automatic, and no other subtitle uses it

    pc2::EditResult tryEdit(const pc2::Edit& edit) const;
    int commit(const pc2::EditResult& result);     // returns the subtitle's index, -1 on failure
    void deleteCue(int index);

    void selectScene(int index, bool seek = true);
    void addScene(pc2::Ms at, const std::string& name, bool endCuesAtCut);
    int cuesAcross(pc2::Ms at) const;              // subtitles of the current scene that a cut would cross
    void renameScene(const std::string& name);
    void deleteScene();
    void followTime(qint64 ms);                    // makes the scene at this time the current one
    void setFollowing(bool on) { following_ = on; }

    void setMeta(const pc2::Document& meta);
    void renameCharacter(const std::string& from, const std::string& to);
    void renameRegion(const std::string& from, const std::string& to);

signals:
    void metaChanged();
    void scenesChanged();      // the list, or which one is current
    void sceneChanged();       // the current scene's content or checks
    void stateChanged();       // modified flag or file names
    void failed(const QString& message);

private:
    pc2::Ms previousEnd(int scene) const;
    pc2::Ms nextStart(int scene) const;
    bool change(const std::function<void()>& write);   // reports exceptions
    bool mutate(const std::function<void()>& write);
    void load(int index);
    void setModified(bool on);
    void adopt();              // after the working file was replaced
    QString claim(QString& path);
    void release();
    pc2::WorkFile::Info info() const;
    void pictureKnown(QSize size);

    pc2::WorkFile work_;
    std::unique_ptr<QLockFile> lock_;
    int current_ = -1;
    pc2::Scene scene_;
    pc2::SceneCheck check_;
    bool modified_ = false, following_ = true;
    QString subtitlePath_, videoPath_;
};
