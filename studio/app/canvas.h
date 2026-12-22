// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QWidget>

#include "session.h"

// The picture with subtitles drawn over it as SPEC 10.2 says a player would, and
// optionally the regions as a grid.
class Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Canvas(Session* session, QWidget* parent = nullptr);

    void setGrid(bool on) { grid_ = on; update(); }
    void setCustomRegions(bool on) { custom_ = on; update(); }
    void setSubtitles(bool on) { subtitles_ = on; update(); }
    void setClickable(bool on);                       // a click picks a region
    void setHighlight(const QString& region) { highlight_ = region; update(); }

    // Show a change being tried out instead of the session's scene. The subtitle
    // `cue` is always shown, outlined, and can be dragged.
    void setDraft(const pc2::EditResult* draft);

    // The region a point belongs to. Where default regions overlap the nearest
    // centre wins; outside all of them, the nearest region.
    static QString regionAt(const pc2::Context& ctx, QPointF units, bool custom);
    QRectF picture() const;
    QSize sizeHint() const override { return {640, 360}; }

    static void drawSubtitle(QPainter& p, const QRectF& picture, const pc2::Context& ctx, const pc2::PlacedCue& cue);

signals:
    void regionClicked(const QString& region, qint64 time);
    void subtitleMenu(int cue, const QPoint& global);
    void dragged(int x, int y);                       // new top left of the draft, in units

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;

private:
    QPointF toUnits(QPointF pos) const;
    const pc2::Context& context() const;
    qint64 time() const;
    const pc2::PlacedCue* draftCue() const;
    void drawGrid(QPainter& p, const QRectF& r) const;

    Session* s_;
    const pc2::EditResult* draft_ = nullptr;
    bool grid_ = false, custom_ = false, subtitles_ = true, clickable_ = false, dragging_ = false;
    QString hover_, highlight_, pressed_;
    qint64 pressTime_ = 0;
    QPointF grab_;
    QImage image_;            // the current frame, converted once
    bool stale_ = true;
};
