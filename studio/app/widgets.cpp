// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "widgets.h"

#include <QColorDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

using namespace pc2;

QIcon swatch(uint32_t colour) {
    QPixmap p(16, 12);
    p.fill(QColor(QRgb(colour)));
    QPainter(&p).drawRect(0, 0, 15, 11);
    QIcon icon(p);
    icon.addPixmap(p, QIcon::Selected);   // not tinted: the colour is the point
    return icon;
}

QString timeText(qint64 ms) { return qs(formatTime(std::max<qint64>(0, ms))); }

// ---- TimeEdit ----

TimeEdit::TimeEdit(QWidget* parent) : QAbstractSpinBox(parent) {
    lineEdit()->setText(timeText(0));
    connect(lineEdit(), &QLineEdit::textEdited, this, [this](const QString& s) {
        auto t = parseTime(s.toStdString());
        QPalette p = palette();
        if (!t) p.setColor(QPalette::Text, Qt::red);
        lineEdit()->setPalette(p);
        if (!t || *t == time_) return;
        time_ = *t;
        emit timeChanged(time_);
    });
    connect(this, &QAbstractSpinBox::editingFinished, this, [this] { setTime(time_); });
}

bool TimeEdit::isValid() const { return parseTime(lineEdit()->text().toStdString()).has_value(); }

QSize TimeEdit::sizeHint() const {
    QSize s = QAbstractSpinBox::sizeHint();
    s.setWidth(fontMetrics().horizontalAdvance("000:00:00.000") + 34);
    return s;
}

void TimeEdit::setTime(qint64 ms) {
    ms = std::clamp<qint64>(ms, 0, 3599999999LL);
    lineEdit()->setText(timeText(ms));
    lineEdit()->setPalette(palette());
    if (ms == time_) return;
    time_ = ms;
    emit timeChanged(ms);
}

void TimeEdit::stepBy(int steps) { setTime(time_ + steps * 100); }

// ---- ColourBox ----

ColourBox::ColourBox(QWidget* parent) : QComboBox(parent) {
    for (const NamedColour& c : kColours) addItem(swatch(c.value), c.name, c.name);
    addItem("Other...");
    setCurrentIndex(-1);
    connect(this, &QComboBox::activated, this, &ColourBox::pick);
}

void ColourBox::setColour(const QString& value) {
    colour_ = value;
    while (count() > int(kColours.size()) + 1) removeItem(count() - 1);
    int i = value.isEmpty() ? -1 : findData(value);
    if (i < 0 && !value.isEmpty()) {
        auto c = parseColour(value.toStdString());
        addItem(c ? swatch(*c) : QIcon(), value, value);
        i = count() - 1;
    }
    setCurrentIndex(i);
}

void ColourBox::pick(int index) {
    QString value = itemData(index).toString();
    if (value.isEmpty()) {   // Other...
        auto now = parseColour(colour_.toStdString());
        QColor c = QColorDialog::getColor(now ? QColor(QRgb(*now)) : QColor(Qt::white), this, "Choose a colour");
        value = c.isValid() ? qs(colourName(c.rgb() & 0xFFFFFF)) : colour_;
    }
    const bool changed = value != colour_;
    setColour(value);
    if (changed) emit colourChanged(value);
}

// ---- DiagnosticList ----

DiagnosticList::DiagnosticList(bool lines, QWidget* parent) : QTreeWidget(parent), lines_(lines) {
    setHeaderLabels({"Type", "Code", "Line", "Description"});
    setColumnHidden(2, !lines);
    setRootIsDecorated(false);
    setUniformRowHeights(true);
    header()->setStretchLastSection(true);
    setColumnWidth(0, 90);
    setColumnWidth(1, 55);
    setColumnWidth(2, 50);
}

void DiagnosticList::show(const std::vector<Diagnostic>& items, const QString& whenEmpty) {
    clear();
    for (const Diagnostic& d : items) {
        auto* row = new QTreeWidgetItem(this, {d.isError() ? "Error" : "Warning", qs(d.code), QString::number(d.line), qs(d.message)});
        row->setIcon(0, style()->standardIcon(d.isError() ? QStyle::SP_MessageBoxCritical : QStyle::SP_MessageBoxWarning));
        row->setToolTip(3, qs(d.message));
        row->setData(0, Qt::UserRole, d.cue);
        row->setData(1, Qt::UserRole, d.line);
    }
    if (items.empty() && !whenEmpty.isEmpty()) {
        auto* row = new QTreeWidgetItem(this, {"OK", "", "", whenEmpty});
        row->setIcon(0, style()->standardIcon(QStyle::SP_DialogApplyButton));
        row->setData(0, Qt::UserRole, -1);
    }
}

// ---- Timeline ----

Timeline::Timeline(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    setMinimumHeight(30);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip("Click to go to a time. The upper row shows scenes, the lower row the current scene's subtitles.");
    connect(&s_->player, &Player::positionChanged, this, qOverload<>(&QWidget::update));
    connect(&s_->player, &Player::durationChanged, this, qOverload<>(&QWidget::update));
    connect(s_, &Session::scenesChanged, this, qOverload<>(&QWidget::update));
    connect(s_, &Session::sceneChanged, this, qOverload<>(&QWidget::update));
}

void Timeline::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setPen(QColor(160, 168, 180));
    p.setBrush(QColor(222, 227, 233));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    const QRect in = rect().adjusted(2, 2, -2, -2);
    const double length = double(std::max<qint64>(1, s_->player.duration()));
    auto x = [&](qint64 t) { return in.left() + int(std::clamp(double(t) / length, 0.0, 1.0) * in.width()); };
    auto bar = [&](qint64 from, qint64 to, int top, QColor fill) {
        p.setPen(QColor(110, 118, 130));
        p.setBrush(fill);
        p.drawRect(x(from), in.top() + top, std::max(2, x(to) - x(from) - 1), 9);
    };
    for (int i = 0; i < int(s_->scenes().size()); ++i) {
        const auto& scene = s_->scenes()[size_t(i)];
        if (scene.start >= 0) bar(scene.start, scene.end, 1, i == s_->current() ? QColor(51, 153, 255) : QColor(246, 247, 249));
    }
    for (const PlacedCue& c : s_->check().resolved.cues)
        bar(c.start, c.stop, 14, c.region < 0 ? QColor(Qt::red) : QColor(QRgb(c.colour)));
    p.fillRect(x(s_->player.position()) - 1, in.top(), 2, in.height(), QColor(200, 0, 0));
}

void Timeline::mousePressEvent(QMouseEvent* e) {
    if (e->buttons() & Qt::LeftButton)
        s_->player.seek(qint64((e->position().x() - 2) / std::max(1, width() - 4) * double(s_->player.duration())));
}
void Timeline::mouseMoveEvent(QMouseEvent* e) { mousePressEvent(e); }

// ---- Transport ----

Transport::Transport(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    auto* rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(4);
    rows->addWidget(new Timeline(session));
    auto* row = new QHBoxLayout;
    row->setSpacing(2);
    rows->addLayout(row);
    Player& player = s_->player;
    auto button = [&](QStyle::StandardPixmap icon, const QString& tip, auto action) {
        auto* b = new QToolButton;
        b->setIcon(style()->standardIcon(icon));
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, action);
        row->addWidget(b);
        return b;
    };
    button(QStyle::SP_MediaSkipBackward, "Go to the start", [&player] { player.seek(0); });
    button(QStyle::SP_MediaSeekBackward, "Back one second (Left)", [&player] { player.seek(player.position() - 1000); });
    play_ = button(QStyle::SP_MediaPlay, "Play or pause (Space)", [&player] { player.setPlaying(!player.isPlaying()); });
    button(QStyle::SP_MediaSeekForward, "Forward one second (Right)", [&player] { player.seek(player.position() + 1000); });
    auto frame = [&](const QString& text, const QString& tip, int by) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, [&player, by] { player.step(by); });
        row->addWidget(b);
    };
    frame("-1 frame", "Back one frame (,)", -1);
    frame("+1 frame", "Forward one frame (.)", 1);
    time_ = new QLabel;
    time_->setContentsMargins(8, 0, 0, 0);
    row->addWidget(time_);
    row->addStretch();
    row->addWidget(new QLabel("Speed:"));
    auto* speed = new QComboBox;
    for (double r : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0}) speed->addItem(QString::number(r) + "x", r);
    speed->setCurrentIndex(3);
    speed->setFocusPolicy(Qt::NoFocus);
    row->addWidget(speed);
    connect(speed, &QComboBox::activated, this, [&player, speed] { player.setRate(speed->currentData().toDouble()); });
    row->addWidget(new QLabel(" Volume:"));
    auto* volume = new QSlider(Qt::Horizontal);
    volume->setRange(0, 100);
    volume->setValue(100);
    volume->setFixedWidth(80);
    volume->setFocusPolicy(Qt::NoFocus);
    row->addWidget(volume);
    connect(volume, &QSlider::valueChanged, this, [&player](int v) { player.setVolume(v); });

    auto showTime = [this] { time_->setText(timeText(s_->player.position()) + " / " + timeText(s_->player.duration())); };
    connect(&player, &Player::positionChanged, this, showTime);
    connect(&player, &Player::durationChanged, this, showTime);
    connect(&player, &Player::playingChanged, this, [this](bool on) {
        play_->setIcon(style()->standardIcon(on ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
    });
    showTime();
}

void Transport::addShortcuts(QWidget* page) {
    Player& player = s_->player;
    auto key = [&](QKeySequence k, auto action) {
        auto* shortcut = new QShortcut(k, page);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, page, action);
    };
    key(Qt::Key_Space, [&player] { player.setPlaying(!player.isPlaying()); });
    key(Qt::Key_Left, [&player] { player.seek(player.position() - 1000); });
    key(Qt::Key_Right, [&player] { player.seek(player.position() + 1000); });
    key(Qt::Key_Comma, [&player] { player.step(-1); });
    key(Qt::Key_Period, [&player] { player.step(1); });
}
