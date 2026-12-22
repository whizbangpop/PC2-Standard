// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "canvas.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

using namespace pc2;

namespace {

QRectF toPixels(const QRectF& picture, const Rect& r) {
    const double sx = picture.width() / kFull, sy = picture.height() / kFull;
    return {picture.x() + r.x * sx, picture.y() + r.y * sy, r.w * sx, r.h * sy};
}

bool inside(const Rect& r, QPointF p) { return p.x() >= r.x && p.x() < r.x + r.w && p.y() >= r.y && p.y() < r.y + r.h; }

}  // namespace

Canvas::Canvas(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    setMinimumSize(320, 180);
    setFocusPolicy(Qt::ClickFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&s_->player, &Player::frameChanged, this, [this] { stale_ = true; update(); });
    connect(&s_->player, &Player::positionChanged, this, qOverload<>(&QWidget::update));
    connect(s_, &Session::sceneChanged, this, qOverload<>(&QWidget::update));
    connect(s_, &Session::metaChanged, this, qOverload<>(&QWidget::update));
}

void Canvas::setClickable(bool on) {
    clickable_ = on;
    setMouseTracking(on);
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}

void Canvas::setDraft(const EditResult* draft) {
    draft_ = draft;
    setMouseTracking(true);
    update();
}

const Context& Canvas::context() const { return draft_ ? draft_->check.context : s_->context(); }

const PlacedCue* Canvas::draftCue() const {
    if (!draft_ || draft_->cue < 0) return nullptr;
    for (const PlacedCue& c : draft_->check.resolved.cues)
        if (c.source == draft_->cue && c.region >= 0) return &c;
    return nullptr;
}

qint64 Canvas::time() const {
    const qint64 t = s_->player.position();
    const PlacedCue* c = draftCue();
    return c && (t < c->start || t >= c->stop) ? c->start : t;
}

QRectF Canvas::picture() const {
    QSizeF shape(context().aspectW, context().aspectH);
    if (!image_.isNull()) shape = image_.size();
    shape.scale(size(), Qt::KeepAspectRatio);
    return {(width() - shape.width()) / 2, (height() - shape.height()) / 2, shape.width(), shape.height()};
}

QPointF Canvas::toUnits(QPointF pos) const {
    const QRectF r = picture();
    return {(pos.x() - r.x()) * kFull / r.width(), (pos.y() - r.y()) * kFull / r.height()};
}

QString Canvas::regionAt(const Context& ctx, QPointF p, bool custom) {
    if (p.x() < 0 || p.y() < 0 || p.x() >= kFull || p.y() >= kFull) return {};
    const RegionInfo* best = nullptr;
    if (custom)
        for (const RegionInfo& r : ctx.regions)
            if (!r.isDefault && inside(r.box, p)
                && (!best || int64_t(r.box.w) * r.box.h < int64_t(best->box.w) * best->box.h)) best = &r;
    if (best) return qs(best->name);
    double bestScore = 1e18;
    for (const RegionInfo& r : ctx.regions) {
        if (!r.isDefault) continue;
        const Rect& b = r.box;
        const double dx = std::max({b.x - p.x(), p.x() - (b.x + b.w), 0.0});
        const double dy = std::max({b.y - p.y(), p.y() - (b.y + b.h), 0.0});
        // Distance to the region first, then distance to its centre.
        const double score = std::hypot(dx, dy) * 1e5 + std::abs(p.x() - (b.x + b.w / 2.0));
        if (score < bestScore) {
            bestScore = score;
            best = &r;
        }
    }
    return best ? qs(best->name) : QString();
}

void Canvas::drawSubtitle(QPainter& p, const QRectF& picture, const Context& ctx, const PlacedCue& cue) {
    const QRectF box = toPixels(picture, cue.box);
    const double lineHeight = box.height() / double(cue.lines.size());
    const double pad = ctx.cellWidth / 2.0 * picture.width() / kFull;
    p.save();
    p.setClipRect(box, Qt::IntersectClip);
    p.fillRect(box, QColor(0, 0, 0, 215));
    QFont font("Arial");
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(std::max(1, int(lineHeight * 5 / 6)));
    p.setFont(font);
    p.setPen(QColor(QRgb(cue.colour)));
    const QFontMetricsF metrics(font);
    for (size_t i = 0; i < cue.lines.size(); ++i) {
        const QString text = qs(cue.lines[i]);
        const double width = metrics.horizontalAdvance(text), room = box.width() - pad;
        const double squeeze = width > room ? room / width : 1;   // condense rather than spill
        const double drawn = width * squeeze;
        const double x = cue.align == Left ? box.x() + pad / 2 : cue.align == Right ? box.right() - pad / 2 - drawn
                                                                                 : box.center().x() - drawn / 2;
        p.save();
        p.setRenderHint(QPainter::TextAntialiasing);
        p.translate(x, box.y() + i * lineHeight + (lineHeight - metrics.height()) / 2 + metrics.ascent());
        p.scale(squeeze, 1);
        p.setLayoutDirection(text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);
        p.drawText(QPointF(0, 0), text);
        p.restore();
    }
    p.restore();
}

void Canvas::drawGrid(QPainter& p, const QRectF& picture) const {
    QFont small = font();
    small.setPixelSize(11);
    p.setFont(small);
    auto outline = [&](const RegionInfo& r, bool strong) {
        const QRectF q = toPixels(picture, r.box).adjusted(0, 0, -1, -1);
        if (strong) p.fillRect(q, QColor(255, 255, 255, 50));
        p.setPen(QPen(QColor(0, 0, 0, 160), 1));
        p.drawRect(q.translated(1, 1));
        p.setPen(QPen(strong ? QColor(Qt::white) : QColor(255, 255, 255, 170), 1,
                      strong ? Qt::SolidLine : r.isDefault ? Qt::DashLine : Qt::DotLine));
        p.drawRect(q);
        const QString name = qs(r.name);
        const bool low = r.anchor == Bottom;   // the label goes away from where text appears
        QRectF label(0, 0, p.fontMetrics().horizontalAdvance(name) + 6, 14);
        label.moveTop(low ? q.top() + 1 : q.bottom() - 14);
        label.moveLeft(r.align == Left ? q.left() + 1 : r.align == Right ? q.right() - label.width()
                                                                        : q.center().x() - label.width() / 2);
        p.fillRect(label, QColor(0, 0, 0, strong ? 200 : 110));
        p.drawText(label, Qt::AlignCenter, name);
    };
    const QString lit = highlight_.isEmpty() ? hover_ : highlight_;
    for (const RegionInfo& r : context().regions)
        if ((r.isDefault || custom_) && qs(r.name) != lit) outline(r, false);
    for (const RegionInfo& r : context().regions)
        if (qs(r.name) == lit) outline(r, true);
}

void Canvas::paintEvent(QPaintEvent*) {
    if (stale_) {
        stale_ = false;
        image_ = s_->player.frame().isValid() ? s_->player.frame().toImage() : QImage();
    }
    QPainter p(this);
    p.fillRect(rect(), QColor(64, 64, 64));
    const QRectF r = picture();
    p.fillRect(r, Qt::black);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!image_.isNull()) p.drawImage(r, image_);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (grid_) drawGrid(p, r);
    if (!subtitles_) return;
    const qint64 t = time();
    const ResolvedScene& scene = draft_ ? draft_->check.resolved : s_->check().resolved;
    const PlacedCue* mine = draftCue();
    for (const PlacedCue& c : scene.cues)
        if (c.region >= 0 && (&c == mine || (c.start <= t && t < c.stop))) drawSubtitle(p, r, context(), c);
    if (mine) {
        const QRectF box = toPixels(r, mine->box).adjusted(0, 0, -1, -1);
        p.setPen(QPen(Qt::black, 1));
        p.drawRect(box);
        p.setPen(QPen(Qt::white, 1, Qt::DashLine));
        p.drawRect(box);
    }
}

void Canvas::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    const QPointF at = toUnits(e->position());
    if (const PlacedCue* c = draftCue(); c && inside(c->box, at)) {
        dragging_ = true;
        grab_ = at - QPointF(c->box.x, c->box.y);
        setCursor(Qt::SizeAllCursor);
    } else if (clickable_) {
        pressed_ = regionAt(context(), at, custom_);
        pressTime_ = s_->player.position();   // the moment of the click, not of the release
    }
}

void Canvas::mouseMoveEvent(QMouseEvent* e) {
    const QPointF at = toUnits(e->position());
    if (dragging_) {
        emit dragged(qRound(at.x() - grab_.x()), qRound(at.y() - grab_.y()));
        return;
    }
    if (draft_) {
        const PlacedCue* c = draftCue();
        setCursor(c && inside(c->box, at) ? Qt::SizeAllCursor : Qt::ArrowCursor);
        return;
    }
    const QString now = clickable_ ? regionAt(context(), at, custom_) : QString();
    if (now != hover_) {
        hover_ = now;
        update();
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    dragging_ = false;
    const QString region = std::exchange(pressed_, {});
    if (!region.isEmpty()) emit regionClicked(region, pressTime_);
}

void Canvas::leaveEvent(QEvent*) {
    hover_.clear();
    update();
}

void Canvas::contextMenuEvent(QContextMenuEvent* e) {
    if (!clickable_) return;
    const QPointF at = toUnits(e->pos());
    const qint64 t = time();
    for (const PlacedCue& c : s_->check().resolved.cues)
        if (c.region >= 0 && c.start <= t && t < c.stop && inside(c.box, at)) {
            emit subtitleMenu(c.source, e->globalPos());
            return;
        }
}
