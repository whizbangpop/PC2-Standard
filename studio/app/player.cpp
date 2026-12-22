// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "player.h"

#include <QAudioDevice>
#include <QMediaMetaData>
#include <QUrl>
#include <algorithm>

Player::Player(QObject* parent) : QObject(parent) {
    connectAudio();
    connect(&devices_, &QMediaDevices::audioOutputsChanged, this, &Player::connectAudio);
    media_.setVideoOutput(&sink_);
    connect(&sink_, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& f) {
        if (!f.isValid()) return;   // keep the last picture on screen when stopping
        frame_ = f;
        if (!announced_ && f.size().isValid()) {
            announced_ = true;
            QSize size = sink_.videoSize();
            emit opened(size.isValid() ? size : f.size());
        }
        emit frameChanged();
        emit positionChanged(position());
    });
    connect(&media_, &QMediaPlayer::positionChanged, this, [this] { emit positionChanged(position()); });
    connect(&media_, &QMediaPlayer::durationChanged, this, [this] { emit durationChanged(duration()); });
    connect(&media_, &QMediaPlayer::playbackStateChanged, this, [this] { emit playingChanged(isPlaying()); });
    connect(&media_, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::LoadedMedia && !ready_) {
            ready_ = true;
            media_.pause();         // shows the first frame
            emit durationChanged(duration());
        }
    });
    connect(&media_, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString& text) {
        if (e != QMediaPlayer::NoError) emit failed(text);
    });
}

// Without a sound device the video plays silently. Some Qt versions crash if they
// are given an output that has no device behind it.
void Player::connectAudio() {
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        media_.setAudioOutput(nullptr);
        return;
    }
    audio_.setDevice(device);
    media_.setAudioOutput(&audio_);
}

void Player::open(const QString& path) {
    close();
    media_.setSource(QUrl::fromLocalFile(path));
}

void Player::close() {
    media_.stop();
    media_.setSource({});
    ready_ = announced_ = false;
    virtual_ = 0;
    frame_ = {};
    emit frameChanged();
    emit durationChanged(duration());
    emit positionChanged(0);
}

bool Player::isPlaying() const { return media_.playbackState() == QMediaPlayer::PlayingState; }

qint64 Player::position() const {
    if (!ready_) return virtual_;
    const qint64 clock = media_.position();
    const qint64 shown = frame_.isValid() && frame_.startTime() >= 0 ? frame_.startTime() / 1000 : -1;
    // The clock runs a little ahead of the picture; what counts is what was on screen.
    return isPlaying() && shown >= 0 && qAbs(shown - clock) < 500 ? shown : clock;
}

qint64 Player::duration() const { return ready_ ? media_.duration() : fallback_; }

void Player::setFallbackDuration(qint64 ms) {
    fallback_ = ms;
    if (!ready_) emit durationChanged(duration());
}

void Player::seek(qint64 ms) {
    ms = std::max<qint64>(0, ms);
    if (ready_) {
        if (media_.duration() > 0) ms = std::min(ms, media_.duration());
        media_.setPosition(ms);
    } else {
        virtual_ = ms;
    }
    emit positionChanged(position());
}

void Player::step(int frames) {
    setPlaying(false);
    const double fps = media_.metaData().value(QMediaMetaData::VideoFrameRate).toDouble();
    seek(position() + qRound64(frames * 1000.0 / (fps > 1 ? fps : 25)));
}

void Player::setPlaying(bool on) {
    if (!ready_ || on == isPlaying()) return;
    if (on) media_.play(); else media_.pause();
}

void Player::setVolume(int percent) { audio_.setVolume(float(percent) / 100); }
void Player::setRate(double rate) { media_.setPlaybackRate(rate); }
