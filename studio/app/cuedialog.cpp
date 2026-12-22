// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "cuedialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>

#include "canvas.h"
#include "widgets.h"

using namespace pc2;

namespace {

const QString kOther = "\x01other";
constexpr int kSnap = 120;   // 1.2 % of the picture

// Shows units (hundredths of a percent) as a percentage.
class PercentBox : public QSpinBox {
public:
    PercentBox() {
        setRange(0, kFull);
        setSingleStep(50);
    }
protected:
    QString textFromValue(int v) const override { return qs(formatPercent(v)); }
    int valueFromText(const QString& s) const override { return qRound(QString(s).remove('%').toDouble() * 100); }
    QValidator::State validate(QString& s, int&) const override {
        bool ok = false;
        const double v = QString(s).remove('%').toDouble(&ok);
        return ok && v >= 0 && v <= 100 ? QValidator::Acceptable : QValidator::Intermediate;
    }
};

Cue newCue(Session* s, const QString& region, qint64 start) {
    Cue c;
    c.start = start;
    c.stop = start + 2500;
    c.region = region.toStdString();
    // Do not run past the next scene or the end of the video.
    qint64 limit = s->player.hasMedia() ? s->player.duration() : 0;
    for (int i = std::max(0, s->current() + 1); i < int(s->scenes().size()); ++i)
        if (s->scenes()[i].start > start) {
            limit = s->scenes()[i].start;
            break;
        }
    if (limit > start) c.stop = std::min<Ms>(c.stop, limit);
    return c;
}

}  // namespace

CueDialog::CueDialog(Session* s, const QString& region, qint64 start, QWidget* parent)
    : CueDialog(s, -1, newCue(s, region, start), parent) {}

CueDialog::CueDialog(Session* s, int cue, QWidget* parent)
    : CueDialog(s, cue, s->scene().cues.at(size_t(cue)), parent) {}

CueDialog::CueDialog(Session* s, int cue, const Cue& start, QWidget* parent) : QDialog(parent), s_(s) {
    edit_.index = cue;
    edit_.cue = start;
    if (cue >= 0 && s_->isOwnRegion(cue)) edit_.ownRegion = start.region;
    setWindowTitle(cue < 0 ? "Add Subtitle" : "Edit Subtitle");
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    s_->setFollowing(false);   // previewing must not move to another scene
    build();

    start_->setTime(start.start);
    stop_->setTime(start.stop);
    text_->setPlainText(qs(start.text));
    region_->setCurrentText(qs(start.region));
    loadColour();
    loading_ = false;
    check();
    if (!edit_.ownRegion.empty()) setCustom(true);
    if (colourOn_->isChecked() || positionOn_->isChecked()) advancedButton_->setChecked(true);
    if (cue >= 0 || qAbs(s_->player.position() - start.start) > 1) s_->player.seek(start.start);
    if (cue >= 0) text_->setFocus(); else speaker_->setFocus();
}

void CueDialog::build() {
    canvas_ = new Canvas(s_);
    canvas_->setMinimumSize(480, 270);
    connect(canvas_, &Canvas::dragged, this, &CueDialog::dragTo);

    auto* outer = new QVBoxLayout(this);
    auto* columns = new QHBoxLayout;
    outer->addLayout(columns, 1);

    auto* left = new QVBoxLayout;
    columns->addLayout(left, 1);
    left->addWidget(canvas_, 1);
    auto* under = new QHBoxLayout;
    left->addLayout(under);
    play_ = new QPushButton(style()->standardIcon(QStyle::SP_MediaPlay), "Play subtitle");
    play_->setAutoDefault(false);
    connect(play_, &QPushButton::clicked, this, &CueDialog::playSubtitle);
    connect(&s_->player, &Player::positionChanged, this, [this](qint64 t) {
        if (stopAt_ >= 0 && t >= stopAt_) {
            stopAt_ = -1;
            s_->player.setPlaying(false);
        }
    });
    under->addWidget(play_);
    under->addWidget(new QLabel("Drag the subtitle to give it its own position."), 1);

    auto* side = new QWidget;
    side->setFixedWidth(360);
    auto* right = new QVBoxLayout(side);
    right->setContentsMargins(0, 0, 0, 0);
    columns->addWidget(side);
    auto* main = new QGroupBox("Subtitle");
    right->addWidget(main);
    auto* form = new QFormLayout(main);

    speaker_ = new QComboBox;
    speaker_->setObjectName("speaker");
    speaker_->setMinimumWidth(220);
    name_ = new QLineEdit;
    name_->setObjectName("name");
    name_->setPlaceholderText("For example: Porter 1");
    fillSpeakers();
    form->addRow("&Character:", speaker_);
    form->addRow("&Name:", name_);
    connect(speaker_, &QComboBox::activated, this, [this] {
        speakerPicked();
        if (name_->isEnabled()) name_->setFocus();
    });
    connect(name_, &QLineEdit::textEdited, this, [this] { loadColour(); check(); });

    auto timeRow = [&](const QString& text, TimeEdit*& edit, const char* name) {
        auto* row = new QHBoxLayout;
        edit = new TimeEdit;
        edit->setObjectName(name);
        auto* here = new QPushButton("Use current");
        here->setAutoDefault(false);
        here->setToolTip("Set to the time of the picture on the left");
        TimeEdit* target = edit;
        connect(here, &QPushButton::clicked, this, [this, target] { target->setTime(s_->player.position()); });
        connect(edit, &TimeEdit::timeChanged, this, &CueDialog::check);
        row->addWidget(edit, 1);
        row->addWidget(here);
        auto* label = new QLabel(text);
        label->setBuddy(edit);
        form->addRow(label, row);
    };
    timeRow("&Start:", start_, "start");
    timeRow("S&top:", stop_, "stop");
    length_ = new QLabel;
    form->addRow("Length:", length_);
    // Follow the start time with the picture, once it stops changing.
    seek_.setSingleShot(true);
    seek_.setInterval(150);
    connect(&seek_, &QTimer::timeout, this, [this] { s_->player.seek(start_->time()); });
    connect(start_, &TimeEdit::timeChanged, this, [this] { if (!loading_) seek_.start(); });

    region_ = new QComboBox;
    region_->setObjectName("region");
    for (const RegionInfo& r : s_->context().regions) region_->addItem(qs(r.name));
    if (region_->findText(qs(edit_.cue.region)) < 0) region_->addItem(qs(edit_.cue.region));
    connect(region_, &QComboBox::activated, this, [this] { setCustom(false); });
    form->addRow("&Region:", region_);

    text_ = new QPlainTextEdit;
    text_->setObjectName("text");
    text_->setTabChangesFocus(true);
    text_->setFixedHeight(text_->fontMetrics().lineSpacing() * 4 + 12);
    connect(text_, &QPlainTextEdit::textChanged, this, &CueDialog::check);
    form->addRow("Te&xt:", text_);

    advancedButton_ = new QPushButton("Advanced >>");
    advancedButton_->setObjectName("advanced");
    advancedButton_->setCheckable(true);
    advancedButton_->setAutoDefault(false);
    right->addWidget(advancedButton_, 0, Qt::AlignLeft);

    advanced_ = new QGroupBox("Advanced options");
    right->addWidget(advanced_);
    auto* grid = new QGridLayout(advanced_);
    colourOn_ = new QCheckBox("Override co&lour:");
    colourOn_->setObjectName("colourOn");
    colour_ = new ColourBox;
    colour_->setObjectName("colour");
    colourStatus_ = new QLabel;
    colourStatus_->setObjectName("colourStatus");
    colourStatus_->setWordWrap(true);
    grid->addWidget(colourOn_, 0, 0);
    grid->addWidget(colour_, 0, 1, 1, 3);
    grid->addWidget(colourStatus_, 1, 0, 1, 4);
    connect(colourOn_, &QCheckBox::toggled, this, [this](bool on) {
        colour_->setEnabled(on);
        if (on && colour_->colour().isEmpty())   // start from the colour it has now
            for (const PlacedCue& c : result_.check.resolved.cues)
                if (c.source == result_.cue) colour_->setColour(qs(colourName(c.colour)));
        if (on && colour_->colour().isEmpty()) colour_->setColour("white");
        check();
    });
    connect(colour_, &ColourBox::colourChanged, this, &CueDialog::check);

    positionOn_ = new QCheckBox("Custom &position");
    positionOn_->setObjectName("positionOn");
    connect(positionOn_, &QCheckBox::clicked, this, &CueDialog::setCustom);
    grid->addWidget(positionOn_, 2, 0, 1, 4);
    x_ = new PercentBox;
    y_ = new PercentBox;
    columns_ = new QSpinBox;
    columns_->setRange(2, std::max(2, kFull / s_->context().cellWidth - 1));
    columns_->setToolTip("Longest line, in characters. Longer lines are wrapped.");
    align_ = new QComboBox;
    align_->addItems({"Left", "Centre", "Right"});
    auto field = [&](const QString& label, QWidget* w, int row, int column) {
        auto* l = new QLabel(label);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(l, row, column);
        grid->addWidget(w, row, column + 1);
    };
    field("From left:", x_, 3, 0);
    field("From top:", y_, 3, 2);
    field("Line length:", columns_, 4, 0);
    field("Align:", align_, 4, 2);
    for (QSpinBox* box : {x_, y_, columns_}) connect(box, &QSpinBox::valueChanged, this, &CueDialog::check);
    connect(align_, &QComboBox::activated, this, &CueDialog::check);
    positionStatus_ = new QLabel;
    positionStatus_->setObjectName("positionStatus");
    positionStatus_->setWordWrap(true);
    grid->addWidget(positionStatus_, 5, 0, 1, 4);
    for (QWidget* w : std::initializer_list<QWidget*>{colour_, x_, y_, columns_, align_}) w->setEnabled(false);
    for (QLabel* l : {colourStatus_, positionStatus_}) {
        l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        l->setFixedHeight(l->fontMetrics().lineSpacing() * 3);
    }
    // Keep its space, so that the picture does not move when it opens during a drag.
    QSizePolicy keep = advanced_->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    advanced_->setSizePolicy(keep);
    advanced_->setVisible(false);
    connect(advancedButton_, &QPushButton::toggled, this, [this](bool on) {
        advanced_->setVisible(on);
        advancedButton_->setText(on ? "Advanced <<" : "Advanced >>");
    });
    right->addStretch();

    outer->addWidget(new QLabel("Checks for this change:"));
    list_ = new DiagnosticList(false);
    list_->setObjectName("checks");
    list_->setFixedHeight(92);
    outer->addWidget(list_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setObjectName("ok");
    ok_->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &CueDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &CueDialog::reject);
    outer->addWidget(buttons);
    auto* finish = new QShortcut(QKeySequence("Ctrl+Return"), this);   // Return is a new line in the text box
    connect(finish, &QShortcut::activated, this, [this] { if (ok_->isEnabled()) accept(); });
}

void CueDialog::fillSpeakers() {
    for (const Block& c : s_->meta().characters) {
        const Prop* p = c.find("colour");
        auto v = p ? parseColour(p->value) : std::nullopt;
        speaker_->addItem(v ? swatch(*v) : QIcon(), qs(c.name), qs(c.name));
    }
    const QStringList unlisted = s_->speakers();
    if (!unlisted.isEmpty() && speaker_->count()) speaker_->insertSeparator(speaker_->count());
    for (const QString& n : unlisted) speaker_->addItem(n, n);
    if (speaker_->count()) speaker_->insertSeparator(speaker_->count());
    speaker_->addItem("Sound effect", "@sfx");
    speaker_->addItem("Music", "@music");
    speaker_->addItem("Other (type a name)", kOther);
    const QString now = qs(edit_.cue.speaker);
    int i = now.isEmpty() ? 0 : speaker_->findData(now);
    if (now.isEmpty() && s_->meta().characters.empty() && unlisted.isEmpty()) i = speaker_->findData(kOther);
    if (i < 0) {
        i = speaker_->findData(kOther);
        name_->setText(now);
    }
    speaker_->setCurrentIndex(i);
    name_->setEnabled(speaker_->currentData() == kOther);
}

QString CueDialog::speaker() const {
    const QString d = speaker_->currentData().toString();
    return d == kOther ? qs(cleanLine(name_->text().toStdString())) : d;
}

void CueDialog::speakerPicked() {
    name_->setEnabled(speaker_->currentData() == kOther);
    loadColour();
    check();
}

void CueDialog::loadColour() {
    // A colour override belongs to the speaker, not to the subtitle.
    if (speaker() == colourSpeaker_ && !loading_) return;
    colourSpeaker_ = speaker();
    const bool was = std::exchange(loading_, true);
    QString value;
    for (const SceneColour& c : s_->scene().colours) if (qs(c.name) == colourSpeaker_) value = qs(c.value);
    colour_->setColour(value);
    colourOn_->setChecked(!value.isEmpty());
    loading_ = was;
}

void CueDialog::setCustom(bool on) {
    loading_ = true;
    positionOn_->setChecked(on);
    for (QWidget* w : std::initializer_list<QWidget*>{x_, y_, columns_, align_}) w->setEnabled(on);
    region_->setEnabled(true);
    if (on) {
        advancedButton_->setChecked(true);
        // Start from where it is now.
        for (const PlacedCue& c : result_.check.resolved.cues) {
            if (c.source != result_.cue || c.region < 0) continue;
            x_->setValue(c.box.x);
            y_->setValue(c.box.y);
            columns_->setValue(result_.check.context.columns(result_.check.context.regions[size_t(c.region)]));
            align_->setCurrentIndex(c.align);
        }
    }
    loading_ = false;
    check();
}

void CueDialog::dragTo(int x, int y) {
    if (result_.cue < 0) return;
    if (!positionOn_->isChecked()) setCustom(true);
    const Context& ctx = s_->context();
    const std::string display = displayText(result_.scene.cues[size_t(result_.cue)]);
    const Rect size = boxFor(ctx, display, columns_->value());
    x = std::clamp(x, 0, std::max(0, kFull - size.w));
    y = std::clamp(y, 0, std::max(0, kFull - size.h));
    int align = align_->currentIndex();
    // Settle into a region's own position when close to it.
    for (const RegionInfo& r : ctx.regions) {
        auto b = boxIn(ctx, r, display);
        if (!b || b->w != size.w || b->h != size.h || qs(r.name) == qs(edit_.ownRegion)) continue;
        if (std::abs(b->x - x) > kSnap || std::abs(b->y - y) > kSnap) continue;
        x = b->x;
        y = b->y;
        align = r.align;
        break;
    }
    loading_ = true;
    x_->setValue(x);
    y_->setValue(y);
    align_->setCurrentIndex(align);
    loading_ = false;
    check();
}

void CueDialog::check() {
    if (loading_) return;
    edit_.cue.speaker = speaker().toStdString();
    edit_.cue.start = start_->time();
    edit_.cue.stop = stop_->time();
    edit_.cue.region = region_->currentText().toStdString();
    edit_.cue.text = text_->toPlainText().toStdString();
    edit_.colour.reset();
    if (colourOn_->isChecked()) edit_.colour = colour_->colour().toStdString();
    edit_.position.reset();
    if (positionOn_->isChecked())
        edit_.position = CustomPosition{x_->value(), y_->value(), columns_->value(), align_->currentIndex()};
    result_ = s_->tryEdit(edit_);
    showResult();
}

void CueDialog::showResult() {
    length_->setText(QString("%1 seconds").arg(double(stop_->time() - start_->time()) / 1000, 0, 'f', 3));
    list_->show(result_.introduced, "This change follows the specification.");
    ok_->setEnabled(result_.legal && start_->isValid() && stop_->isValid());
    canvas_->setDraft(&result_);

    // Whether the colour may be used is judged on its own: with and without it.
    QString colour = "The character's colour is chosen automatically.";
    if (colourOn_->isChecked() && result_.cue >= 0) {
        Edit plain = edit_;
        plain.colour.reset();
        const EditResult without = s_->tryEdit(plain);
        const auto caused = introduced(without.check.report, result_.check.report, -1);
        const bool legal = std::none_of(caused.begin(), caused.end(), [](const Diagnostic& d) { return d.isError(); });
        QStringList why;
        for (const Diagnostic& d : caused) why << qs(d.code + ": " + d.message);
        if (soundKind(edit_.cue.speaker)) why = {"sounds always use the sound colour."};
        colour = !legal      ? "NOT ALLOWED: " + why.join("; ")
                 : why.empty() ? "Allowed. Applies to " + speaker() + " for the whole of this scene."
                             : "Allowed, with a warning. " + why.join("; ");
    }
    colourStatus_->setText(colour);

    QString where = "The subtitle is placed by its region.";
    if (positionOn_->isChecked() && result_.cue >= 0) {
        const QString name = qs(result_.scene.cues[size_t(result_.cue)].region);
        where = result_.regionChange == RegionChange::Added    ? "A new region '" + name + "' will be added for this position."
                : result_.regionChange == RegionChange::Updated ? "Region '" + name + "' will be moved to this position."
                                                               : "Region '" + name + "' already covers this position. No new region is needed.";
    }
    positionStatus_->setText(where);
}

void CueDialog::playSubtitle() {
    if (!s_->player.hasMedia()) return;
    s_->player.seek(start_->time());
    stopAt_ = stop_->time();
    s_->player.setPlaying(true);
}

void CueDialog::accept() {
    if (!result_.legal) return;
    saved_ = s_->commit(result_);
    if (saved_ >= 0) QDialog::accept();
}

void CueDialog::done(int result) {
    seek_.stop();
    canvas_->setDraft(nullptr);
    s_->player.setPlaying(false);
    s_->setFollowing(true);
    QDialog::done(result);
}
