// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QObject>
#include <QSize>
#include <QVideoFrame>
#include <QVideoSink>

// The one media player, shared by every view. Without a video it still keeps a
// position, so subtitles can be looked through on a black picture.
class Player : public QObject {
    Q_OBJECT
public:
    explicit Player(QObject* parent = nullptr);
    void open(const QString& path);
    void close();
    bool hasMedia() const { return ready_; }
    bool isPlaying() const;
    qint64 position() const;          // of the frame on screen where that is known
    qint64 duration() const;
    void setFallbackDuration(qint64 ms);   // when there is no video
    void seek(qint64 ms);
    void step(int frames);
    void setPlaying(bool on);
    void setVolume(int percent);
    void setRate(double rate);
    const QVideoFrame& frame() const { return frame_; }

signals:
    void frameChanged();
    void positionChanged(qint64 ms);
    void durationChanged(qint64 ms);
    void playingChanged(bool playing);
    void opened(QSize pictureSize);
    void failed(const QString& message);

private:
    void connectAudio();

    QMediaDevices devices_;
    QAudioOutput audio_;
    QVideoSink sink_;
    QMediaPlayer media_;
    QVideoFrame frame_;
    qint64 virtual_ = 0, fallback_ = 0;
    bool ready_ = false, announced_ = false;
};
