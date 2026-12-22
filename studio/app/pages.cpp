// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "pages.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

#include "canvas.h"
#include "cuedialog.h"
#include "propform.h"
#include "widgets.h"

using namespace pc2;

namespace {

constexpr int kRemove = -2;

QPushButton* button(const QString& text, QBoxLayout* into) {
    auto* b = new QPushButton(text);
    b->setFocusPolicy(Qt::TabFocus);
    into->addWidget(b);
    return b;
}

QTreeWidget* table(const QStringList& columns) {
    auto* t = new QTreeWidget;
    t->setHeaderLabels(columns);
    t->setRootIsDecorated(false);
    t->setUniformRowHeights(true);
    t->setAllColumnsShowFocus(true);
    return t;
}

}  // namespace

// ==== Home ====================================================================================

HomePage::HomePage(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    auto* columns = new QHBoxLayout(this);
    auto* left = new QVBoxLayout;
    columns->addLayout(left);

    auto* open = new QGroupBox("Open");
    open->setFixedWidth(250);
    auto* in = new QVBoxLayout(open);
    connect(button("Open video...", in), &QPushButton::clicked, this, &HomePage::openVideo);
    connect(button("Open subtitles...", in), &QPushButton::clicked, this, &HomePage::openSubtitles);
    left->addWidget(open);

    auto* now = new QGroupBox("Current files");
    now->setFixedWidth(250);
    auto* form = new QFormLayout(now);
    video_ = new QLabel;
    subtitles_ = new QLabel;
    for (QLabel* l : {video_, subtitles_}) l->setWordWrap(true);
    form->addRow("Video:", video_);
    form->addRow("Subtitles:", subtitles_);
    left->addWidget(now);

    auto* files = new QGroupBox("Recent files");
    files->setFixedWidth(250);
    in = new QVBoxLayout(files);
    recent_ = new QListWidget;
    in->addWidget(recent_);
    connect(recent_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem* i) { emit openRecent(i->data(Qt::UserRole).toString()); });
    left->addWidget(files, 1);

    auto* right = new QVBoxLayout;
    columns->addLayout(right, 1);
    auto* canvas = new Canvas(session);
    right->addWidget(canvas, 1);
    setFocusProxy(canvas);   // so that the playback keys work straight away
    auto* transport = new Transport(session);
    transport->addShortcuts(this);
    right->addWidget(transport);
    auto* show = new QCheckBox("Show subtitles");
    show->setChecked(true);
    connect(show, &QCheckBox::toggled, canvas, &Canvas::setSubtitles);
    right->addWidget(show);

    auto files_changed = [this] {
        auto name = [](const QString& p) { return p.isEmpty() ? QString("(none)") : QFileInfo(p).fileName(); };
        video_->setText(name(s_->videoPath()));
        subtitles_->setText(s_->subtitlePath().isEmpty() ? "(not saved yet)" : name(s_->subtitlePath()));
    };
    connect(session, &Session::stateChanged, this, files_changed);
    files_changed();
}

void HomePage::setRecent(const QStringList& files) {
    recent_->clear();
    for (const QString& f : files) {
        auto* item = new QListWidgetItem(QFileInfo(f).fileName(), recent_);
        item->setData(Qt::UserRole, f);
        item->setToolTip(QDir::toNativeSeparators(f));
    }
}

// ==== Workspace ===============================================================================

WorkspacePage::WorkspacePage(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    auto* outer = new QVBoxLayout(this);
    auto* split = new QSplitter;
    split->setChildrenCollapsible(false);
    outer->addWidget(split);

    auto* left = new QWidget;
    auto* l = new QVBoxLayout(left);
    l->setContentsMargins(0, 0, 0, 0);
    canvas_ = new Canvas(session);
    canvas_->setObjectName("workspaceCanvas");
    canvas_->setGrid(true);
    canvas_->setClickable(true);
    l->addWidget(canvas_, 1);
    setFocusProxy(canvas_);
    auto* transport = new Transport(session);
    transport->addShortcuts(this);
    l->addWidget(transport);
    auto* options = new QHBoxLayout;
    l->addLayout(options);
    auto option = [&](const QString& text, bool on, void (Canvas::*set)(bool)) {
        auto* c = new QCheckBox(text);
        c->setChecked(on);
        c->setFocusPolicy(Qt::TabFocus);
        connect(c, &QCheckBox::toggled, canvas_, set);
        options->addWidget(c);
    };
    option("Region grid", true, &Canvas::setGrid);
    option("Custom regions", false, &Canvas::setCustomRegions);
    option("Subtitles", true, &Canvas::setSubtitles);
    options->addStretch();
    options->addWidget(new QLabel("Click the picture to add a subtitle there."));
    split->addWidget(left);

    auto* right = new QSplitter(Qt::Vertical);
    right->setChildrenCollapsible(false);
    split->addWidget(right);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setSizes({680, 480});

    auto* scenes = new QGroupBox("Scenes");
    auto* box = new QVBoxLayout(scenes);
    scenes_ = table({"No.", "Name", "Start", "End", "Subtitles"});
    scenes_->setObjectName("scenes");
    scenes_->setColumnWidth(0, 34);
    scenes_->setColumnWidth(1, 120);
    scenes_->setColumnWidth(2, 92);
    scenes_->setColumnWidth(3, 92);
    box->addWidget(scenes_);
    auto* row = new QHBoxLayout;
    box->addLayout(row);
    auto* add = button("New scene here...", row);
    add->setToolTip("Starts a scene at the current time. Later subtitles in this scene move into it.");
    auto* rename = button("Rename...", row);
    auto* removeScene = button("Delete...", row);
    row->addStretch();
    right->addWidget(scenes);

    auto* cues = new QGroupBox("Subtitles in this scene");
    box = new QVBoxLayout(cues);
    cues_ = table({"Start", "Stop", "Character", "Region", "Text"});
    cues_->setObjectName("cues");
    cues_->setColumnWidth(0, 88);
    cues_->setColumnWidth(1, 88);
    cues_->setColumnWidth(2, 90);
    cues_->setColumnWidth(3, 80);
    cues_->setContextMenuPolicy(Qt::CustomContextMenu);
    box->addWidget(cues_);
    row = new QHBoxLayout;
    box->addLayout(row);
    auto* editCue = button("Edit...", row);
    auto* removeCue = button("Delete...", row);
    row->addStretch();
    right->addWidget(cues);

    auto* checks = new QGroupBox("Checks for this scene");
    box = new QVBoxLayout(checks);
    checks_ = new DiagnosticList(false);
    box->addWidget(checks_);
    right->addWidget(checks);
    right->setStretchFactor(0, 2);
    right->setStretchFactor(1, 4);
    right->setStretchFactor(2, 2);

    connect(canvas_, &Canvas::regionClicked, this, &WorkspacePage::addAt);
    auto menu = [this](int cue, const QPoint& at) {
        QMenu m;
        QAction* e = m.addAction("Edit...");
        QAction* d = m.addAction("Delete...");
        QAction* chosen = m.exec(at);
        if (chosen == e) edit(cue);
        else if (chosen == d) remove(cue);
    };
    connect(canvas_, &Canvas::subtitleMenu, this, menu);
    connect(cues_, &QTreeWidget::customContextMenuRequested, this, [this, menu](const QPoint& p) {
        if (auto* i = cues_->itemAt(p)) menu(i->data(0, Qt::UserRole).toInt(), cues_->viewport()->mapToGlobal(p));
    });
    connect(cues_, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem* i) { edit(i->data(0, Qt::UserRole).toInt()); });
    connect(cues_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* i) {
        if (!filling_ && i) s_->player.seek(s_->scene().cues[i->data(0, Qt::UserRole).toUInt()].start);
    });
    connect(checks_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* i) {
        if (const int cue = i->data(0, Qt::UserRole).toInt(); cue >= 0) edit(cue);
    });
    connect(editCue, &QPushButton::clicked, this, [this] { if (selected() >= 0) edit(selected()); });
    connect(removeCue, &QPushButton::clicked, this, [this] { if (selected() >= 0) remove(selected()); });
    connect(scenes_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* i) {
        // Later, because this rebuilds the list that is sending the signal.
        if (!filling_ && i) {
            const int index = scenes_->indexOfTopLevelItem(i);
            QMetaObject::invokeMethod(this, [this, index] { s_->selectScene(index); }, Qt::QueuedConnection);
        }
    });
    connect(add, &QPushButton::clicked, this, &WorkspacePage::newScene);
    connect(rename, &QPushButton::clicked, this, [this] {
        if (s_->current() < 0) return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Rename Scene", "Scene name:", QLineEdit::Normal,
                                                   qs(s_->scene().name), &ok);
        if (ok) s_->renameScene(name.toStdString());
    });
    connect(removeScene, &QPushButton::clicked, this, [this] {
        if (s_->current() < 0) return;
        const int n = int(s_->scene().cues.size());
        if (n && QMessageBox::question(this, "Delete Scene",
                                       QString("Delete this scene and its %1 subtitle(s)?").arg(n)) != QMessageBox::Yes) return;
        s_->deleteScene();
    });
    connect(session, &Session::scenesChanged, this, &WorkspacePage::showScenes);
    connect(session, &Session::sceneChanged, this, &WorkspacePage::showCues);
    showScenes();
    showCues();
}

int WorkspacePage::selected() const {
    auto* i = cues_->currentItem();
    return i ? i->data(0, Qt::UserRole).toInt() : -1;
}

void WorkspacePage::select(int cue) {
    for (int i = 0; i < cues_->topLevelItemCount(); ++i)
        if (cues_->topLevelItem(i)->data(0, Qt::UserRole).toInt() == cue) cues_->setCurrentItem(cues_->topLevelItem(i));
}

void WorkspacePage::showScenes() {
    filling_ = true;
    scenes_->clear();
    for (int i = 0; i < int(s_->scenes().size()); ++i) {
        const auto& r = s_->scenes()[i];
        auto* row = new QTreeWidgetItem(scenes_, {QString::number(i + 1), r.name.empty() ? "(no name)" : qs(r.name),
                                                  r.start < 0 ? "" : timeText(r.start), r.start < 0 ? "" : timeText(r.end),
                                                  QString::number(r.cues)});
        if (i == s_->current()) scenes_->setCurrentItem(row);
    }
    filling_ = false;
}

void WorkspacePage::showCues() {
    filling_ = true;
    const int keep = selected();
    cues_->clear();
    const auto& cues = s_->scene().cues;
    for (int i = 0; i < int(cues.size()); ++i) {
        const Cue& c = cues[i];
        auto* row = new QTreeWidgetItem(cues_, {timeText(c.start), timeText(c.stop), qs(c.speaker), qs(c.region),
                                                qs(c.text).replace('\n', " / ")});
        row->setData(0, Qt::UserRole, i);
        for (const PlacedCue& p : s_->check().resolved.cues)
            if (p.source == i) row->setIcon(2, swatch(p.colour));
        if (i == keep) cues_->setCurrentItem(row);
    }
    checks_->show(s_->check().report.items, "No problems in this scene.");
    filling_ = false;
}

void WorkspacePage::addAt(const QString& region, qint64 time) {
    const bool playing = s_->player.isPlaying();
    s_->player.setPlaying(false);
    s_->followTime(time);
    CueDialog dialog(s_, region, time, this);
    dialog.exec();
    filling_ = true;   // selecting it should not move the video
    if (dialog.savedIndex() >= 0) select(dialog.savedIndex());
    filling_ = false;
    s_->player.seek(time);
    s_->player.setPlaying(playing);
}

void WorkspacePage::edit(int cue) {
    s_->player.setPlaying(false);
    CueDialog dialog(s_, cue, this);
    dialog.exec();
    if (dialog.savedIndex() >= 0) select(dialog.savedIndex());
}

void WorkspacePage::remove(int cue) {
    const Cue& c = s_->scene().cues[size_t(cue)];
    if (QMessageBox::question(this, "Delete Subtitle", "Delete this subtitle?\n\n" + qs(c.speaker + ": " + c.text))
        == QMessageBox::Yes)
        s_->deleteCue(cue);
}

void WorkspacePage::newScene() {
    const qint64 at = s_->player.position();
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New Scene", "Name of the scene starting at " + timeText(at) + ":",
                                               QLineEdit::Normal, "", &ok);
    if (!ok) return;
    s_->followTime(at);
    bool cut = false;
    if (const int n = s_->cuesAcross(at)) {
        if (QMessageBox::question(this, "New Scene",
                QString("%1 subtitle(s) are still showing at %2. Scenes cannot overlap, so they must end at the cut.\n\n"
                        "End them there?").arg(n).arg(timeText(at)),
                QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes) return;
        cut = true;
    }
    s_->addScene(at, name.toStdString(), cut);
}

// ==== Metadata ================================================================================

MetadataPage::MetadataPage(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    auto* outer = new QVBoxLayout(this);
    auto* tabs = new QTabWidget;
    tabs->setObjectName("metadataTabs");
    tabs->addTab(generalTab(), "File Details");
    tabs->addTab(charactersTab(), "Characters");
    tabs->addTab(regionsTab(), "Regions");
    outer->addWidget(tabs, 1);
    auto* box = new QGroupBox("Checks for the metadata");
    auto* in = new QVBoxLayout(box);
    checks_ = new DiagnosticList(false);
    checks_->setFixedHeight(100);
    in->addWidget(checks_);
    outer->addWidget(box);
    connect(session, &Session::metaChanged, this, &MetadataPage::refresh);
    refresh();
}

QWidget* MetadataPage::generalTab() {
    auto* page = new QWidget;
    auto* columns = new QHBoxLayout(page);
    general_ = new PropForm({
        {"title", "Title", PropForm::Text, {}, {}},
        {"description", "Description", PropForm::Text, {}, {}},
        {"language", "Language (required)", PropForm::Text, "Language tag, such as en-GB", {}},
        {"season", "Season", PropForm::Text, {}, {}},
        {"episode", "Episode", PropForm::Text, {}, {}},
        {"imdb", "IMDb title", PropForm::Text, "Such as tt0000001", {}},
        {"author", "Subtitles by", PropForm::Text, {}, {}},
        {"created", "Created", PropForm::Text, "YYYY-MM-DD", {}},
        {"aspect", "Picture shape", PropForm::Editable, "16:9 if left empty", {"", "16:9", "4:3", "21:9", "1:1", "9:16"}},
        {"palette", "Palette", PropForm::Text, "Standard palette if left empty", {}},
    });
    general_->setObjectName("general");
    connect(general_, &PropForm::changed, this, [this](const std::vector<Prop>& props) {
        Document d = s_->meta();
        d.meta = props;
        s_->setMeta(d);
    });
    columns->addWidget(general_, 3);

    auto* box = new QGroupBox("Automatic colours");
    auto* in = new QVBoxLayout(box);
    auto* note = new QLabel("Given in this order to anyone without a colour of their own.");
    note->setWordWrap(true);
    in->addWidget(note);
    palette_ = new QListWidget;
    in->addWidget(palette_);
    auto* add = new ColourBox;
    add->setPlaceholderText("Add a colour...");
    in->addWidget(add);
    connect(add, &ColourBox::colourChanged, this, [this, add](const QString& value) {
        auto c = parseColour(value.toStdString());
        add->setColour("");
        std::vector<uint32_t> all = s_->context().palette;
        if (!c || std::find(all.begin(), all.end(), *c) != all.end()) return;
        all.push_back(*c);
        storePalette(all);
    });
    auto* row = new QHBoxLayout;
    in->addLayout(row);
    connect(button("Up", row), &QPushButton::clicked, this, [this] { changePalette(palette_->currentRow(), palette_->currentRow() - 1); });
    connect(button("Down", row), &QPushButton::clicked, this, [this] { changePalette(palette_->currentRow(), palette_->currentRow() + 1); });
    connect(button("Remove", row), &QPushButton::clicked, this, [this] { changePalette(palette_->currentRow(), kRemove); });
    connect(button("Standard", row), &QPushButton::clicked, this, [this] { storePalette({}); });
    columns->addWidget(box, 1);
    return page;
}

void MetadataPage::changePalette(int from, int to) {
    std::vector<uint32_t> all = s_->context().palette;
    const bool remove = to == kRemove;
    if (from < 0 || from >= int(all.size()) || to >= int(all.size()) || (to < 0 && !remove)) return;
    const uint32_t c = all[size_t(from)];
    all.erase(all.begin() + from);
    if (!remove) all.insert(all.begin() + to, c);
    if (all.empty()) return;
    storePalette(all);
    palette_->setCurrentRow(remove ? std::min(from, int(all.size()) - 1) : to);
}

void MetadataPage::storePalette(const std::vector<uint32_t>& colours) {
    Document d = s_->meta();
    std::string value;
    for (uint32_t c : colours) value += (value.empty() ? "" : ", ") + colourName(c);
    auto it = std::find_if(d.meta.begin(), d.meta.end(), [](const Prop& p) { return p.key == "palette"; });
    if (value.empty()) {
        if (it != d.meta.end()) d.meta.erase(it);
    } else if (it != d.meta.end()) {
        it->value = value;
    } else {
        Prop p;
        p.key = "palette";
        p.value = value;
        d.meta.push_back(p);
    }
    s_->setMeta(d);
}

QWidget* MetadataPage::charactersTab() {
    auto* page = new QWidget;
    auto* columns = new QHBoxLayout(page);
    auto* left = new QVBoxLayout;
    columns->addLayout(left, 1);
    left->addWidget(new QLabel("Key characters:"));
    characters_ = new QListWidget;
    characters_->setObjectName("characters");
    left->addWidget(characters_);
    auto* row = new QHBoxLayout;
    left->addLayout(row);
    auto* add = button("Add...", row);
    add->setObjectName("addCharacter");
    connect(add, &QPushButton::clicked, this, [this] { addBlock(false); });
    connect(button("Remove...", row), &QPushButton::clicked, this, [this] { removeBlock(false); });
    row->addStretch();

    auto* box = new QGroupBox("Character");
    auto* in = new QVBoxLayout(box);
    auto* top = new QFormLayout;
    characterName_ = new QLineEdit;
    top->addRow("Name:", characterName_);
    in->addLayout(top);
    character_ = new PropForm({
        {"colour", "Preferred colour", PropForm::Colour, "Used in every scene unless someone else already has it", {}},
        {"actor", "Actor", PropForm::Text, {}, {}},
        {"description", "Description", PropForm::Text, {}, {}},
        {"imdb", "IMDb name", PropForm::Text, "Such as nm0000001", {}},
    });
    in->addWidget(character_, 1);
    columns->addWidget(box, 2);
    connect(characters_, &QListWidget::currentRowChanged, this, [this] { if (!filling_) showBlock(false); });
    connect(characterName_, &QLineEdit::editingFinished, this, [this] { renameBlock(false); });
    connect(character_, &PropForm::changed, this, [this](const std::vector<Prop>& props) {
        const int i = characters_->currentRow();
        if (i < 0) return;
        Document d = s_->meta();
        d.characters[size_t(i)].props = props;
        s_->setMeta(d);
    });
    return page;
}

QWidget* MetadataPage::regionsTab() {
    auto* page = new QWidget;
    auto* columns = new QHBoxLayout(page);
    auto* left = new QVBoxLayout;
    columns->addLayout(left, 1);
    left->addWidget(new QLabel("Custom regions:"));
    regions_ = new QListWidget;
    left->addWidget(regions_);
    auto* row = new QHBoxLayout;
    left->addLayout(row);
    connect(button("Add...", row), &QPushButton::clicked, this, [this] { addBlock(true); });
    connect(button("Remove...", row), &QPushButton::clicked, this, [this] { removeBlock(true); });
    row->addStretch();

    auto* box = new QGroupBox("Region");
    auto* in = new QVBoxLayout(box);
    auto* top = new QFormLayout;
    regionName_ = new QLineEdit;
    top->addRow("Name:", regionName_);
    in->addLayout(top);
    region_ = new PropForm({
        {"x", "From left", PropForm::Text, "Such as 30%", {}},
        {"y", "From top", PropForm::Text, "Such as 40%", {}},
        {"width", "Width", PropForm::Text, "Such as 40%", {}},
        {"height", "Height", PropForm::Text, "Such as 12.5%", {}},
        {"align", "Align", PropForm::Choice, {}, {"centre", "left", "right"}},
        {"anchor", "Anchor", PropForm::Choice, {}, {"bottom", "middle", "top"}},
        {"description", "Description", PropForm::Text, {}, {}},
    });
    in->addWidget(region_, 1);
    columns->addWidget(box, 2);

    auto* right = new QVBoxLayout;
    columns->addLayout(right, 3);
    right->addWidget(new QLabel("All regions (dashed: default, dotted: custom):"));
    map_ = new Canvas(s_);
    map_->setGrid(true);
    map_->setCustomRegions(true);
    map_->setSubtitles(false);
    right->addWidget(map_, 1);

    connect(regions_, &QListWidget::currentRowChanged, this, [this] { if (!filling_) showBlock(true); });
    connect(regionName_, &QLineEdit::editingFinished, this, [this] { renameBlock(true); });
    connect(region_, &PropForm::changed, this, [this](std::vector<Prop> props) {
        const int i = regions_->currentRow();
        if (i < 0) return;
        for (Prop& p : props)   // "30" is taken to mean "30%"
            if (p.key == "x" || p.key == "y" || p.key == "width" || p.key == "height") {
                bool number = false;
                const double v = qs(p.value).toDouble(&number);
                if (number && v >= 0 && v <= 100) p.value = formatPercent(qRound(v * 100));
            }
        Document d = s_->meta();
        d.regions[size_t(i)].props = props;
        s_->setMeta(d);
    });
    return page;
}

void MetadataPage::refresh() {
    filling_ = true;
    const Document& d = s_->meta();
    general_->setProps(d.meta);
    const int colour = palette_->currentRow();
    palette_->clear();
    for (uint32_t c : s_->context().palette) palette_->addItem(new QListWidgetItem(swatch(c), qs(colourName(c))));
    palette_->setCurrentRow(std::min(colour, palette_->count() - 1));
    auto fill = [](QListWidget* list, const std::vector<Block>& blocks) {
        const int row = list->currentRow();
        list->clear();
        for (const Block& b : blocks) {
            const Prop* p = b.find("colour");
            auto c = p ? parseColour(p->value) : std::nullopt;
            list->addItem(new QListWidgetItem(c ? swatch(*c) : QIcon(), qs(b.name)));
        }
        list->setCurrentRow(std::clamp(row, blocks.empty() ? -1 : 0, int(blocks.size()) - 1));
    };
    fill(characters_, d.characters);
    fill(regions_, d.regions);
    filling_ = false;
    showBlock(false);
    showBlock(true);

    Report report;
    Document own = parse("PC2 1.0\n" + writeMetadata(d), report);
    checkMetadata(own, report);
    checks_->show(report.items, "No problems in the metadata.");
}

void MetadataPage::showBlock(bool region) {
    const auto& blocks = region ? s_->meta().regions : s_->meta().characters;
    const int i = (region ? regions_ : characters_)->currentRow();
    const bool any = i >= 0 && i < int(blocks.size());
    QLineEdit* name = region ? regionName_ : characterName_;
    PropForm* form = region ? region_ : character_;
    name->setText(any ? qs(blocks[size_t(i)].name) : "");
    name->setEnabled(any);
    form->setProps(any ? blocks[size_t(i)].props : std::vector<Prop>{});
    form->setEnabled(any);
    if (region) map_->setHighlight(name->text());
}

void MetadataPage::addBlock(bool region) {
    bool ok = false;
    const QString typed = QInputDialog::getText(this, region ? "Add Region" : "Add Character",
                                                region ? "Region name (a-z, 0-9 and -):" : "Character name:",
                                                QLineEdit::Normal, "", &ok);
    if (!ok) return;
    Document d = s_->meta();
    std::string name = cleanLine(typed.toStdString());
    QString problem;
    if (region) {
        if (!isRegionName(name)) problem = "Use a-z, 0-9 and '-', starting with a letter.";
        else if (s_->context().regionIndex(name) >= 0 || d.region(name)) problem = "There is already a region with that name.";
    } else {
        if (speakerProblem(name).size() || soundKind(name)) problem = "That name cannot be used. It must not be empty, contain '|' or start with '@'.";
        else if (d.character(name)) problem = "There is already a character with that name.";
    }
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, "Metadata", problem);
        return;
    }
    if (region) {
        RegionInfo r;
        r.name = name;
        r.box = {3000, 4000, 4000, 1500};
        d.regions.push_back(regionBlock(r));
    } else {
        // Offer the first colour nobody has.
        std::vector<uint32_t> taken;
        for (const auto& c : s_->context().characters) if (c.second) taken.push_back(*c.second);
        uint32_t colour = s_->context().palette[0];
        for (uint32_t c : s_->context().palette)
            if (std::find(taken.begin(), taken.end(), c) == taken.end()) { colour = c; break; }
        Block b;
        b.name = name;
        Prop p;
        p.key = "colour";
        p.value = colourName(colour);
        b.props.push_back(p);
        d.characters.push_back(b);
    }
    s_->setMeta(d);
    QListWidget* list = region ? regions_ : characters_;
    list->setCurrentRow(list->count() - 1);
}

void MetadataPage::removeBlock(bool region) {
    const int i = (region ? regions_ : characters_)->currentRow();
    Document d = s_->meta();
    auto& blocks = region ? d.regions : d.characters;
    if (i < 0 || i >= int(blocks.size())) return;
    const std::string name = blocks[size_t(i)].name;
    if (region) {
        if (const int n = s_->regionUses(name)) {
            QMessageBox::warning(this, "Remove Region",
                                 QString("Region '%1' is used by subtitles in %2 scene(s). Move them first.").arg(qs(name)).arg(n));
            return;
        }
    } else if (QMessageBox::question(this, "Remove Character",
                   "Remove '" + qs(name) + "'?\n\nTheir subtitles stay, but their colour will be chosen automatically in each scene.")
               != QMessageBox::Yes) {
        return;
    }
    blocks.erase(blocks.begin() + i);
    s_->setMeta(d);
}

void MetadataPage::renameBlock(bool region) {
    QLineEdit* edit = region ? regionName_ : characterName_;
    const int i = (region ? regions_ : characters_)->currentRow();
    const Document& d = s_->meta();
    const auto& blocks = region ? d.regions : d.characters;
    if (i < 0 || i >= int(blocks.size())) return;
    const std::string from = blocks[size_t(i)].name, to = cleanLine(edit->text().toStdString());
    if (from == to) return;
    const bool ok = region ? isRegionName(to) && !d.region(to) && s_->context().regionIndex(to) < 0
                           : speakerProblem(to).empty() && !soundKind(to) && !d.character(to);
    if (!ok) {
        edit->setText(qs(from));   // first, or losing focus to the message would ask again
        QMessageBox::warning(this, "Metadata", "'" + qs(to) + "' cannot be used, or is already taken.");
        return;
    }
    if (region) s_->renameRegion(from, to); else s_->renameCharacter(from, to);
}

// ==== Render / Export =========================================================================

ExportPage::ExportPage(Session* session, QWidget* parent) : QWidget(parent), s_(session) {
    auto* outer = new QVBoxLayout(this);
    auto* box = new QGroupBox("Output");
    auto* form = new QFormLayout(box);
    auto* row = new QHBoxLayout;
    target_ = new QLineEdit;
    target_->setObjectName("target");
    row->addWidget(target_, 1);
    auto* browse = button("Browse...", row);
    form->addRow("Compiled file:", row);
    source_ = new QCheckBox("Also save the subtitle source (.pc2) next to it");
    source_->setObjectName("alsoSource");
    source_->setChecked(true);
    form->addRow("", source_);
    outer->addWidget(box);

    row = new QHBoxLayout;
    outer->addLayout(row);
    auto* check = button("Run full check", row);
    check->setObjectName("runCheck");
    auto* go = button("Check and compile", row);
    go->setObjectName("compile");
    row->addStretch();
    summary_ = new QLabel("Not checked yet.");
    summary_->setObjectName("summary");
    summary_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    summary_->setMinimumHeight(summary_->fontMetrics().lineSpacing() * 3 + 4);
    summary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    outer->addWidget(summary_);
    list_ = new DiagnosticList(true);
    list_->setObjectName("results");
    outer->addWidget(list_, 1);
    outer->addWidget(new QLabel("Double-click a line to go to that subtitle. Line numbers are those of the saved .pc2 file."));

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, "Compiled File", target_->text(), "Compiled PC2 subtitles (*.pc2c)");
        if (!f.isEmpty()) setTarget(f);
    });
    connect(check, &QPushButton::clicked, this, [this] { runCheck(); });
    connect(go, &QPushButton::clicked, this, &ExportPage::compile);
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* i) {
        const int line = i->data(1, Qt::UserRole).toInt();
        Report unused;
        const Document d = parse(s_->source(), unused);
        for (int s = int(d.scenes.size()) - 1; s >= 0; --s) {
            if (d.scenes[size_t(s)].line > line) continue;
            int cue = -1;
            const auto& cues = d.scenes[size_t(s)].cues;
            for (int c = 0; c < int(cues.size()); ++c) if (cues[size_t(c)].line == line) cue = c;
            emit goTo(s, cue);
            return;
        }
        emit goTo(-1, -1);
    });
    connect(session, &Session::stateChanged, this, &ExportPage::suggestTarget);
    auto stale = [this] {
        list_->clear();
        summary_->setText("Not checked since the last change.");
    };
    connect(session, &Session::metaChanged, this, stale);
    connect(session, &Session::scenesChanged, this, stale);
    suggestTarget();
}

void ExportPage::setTarget(const QString& path) {
    target_->setText(QDir::toNativeSeparators(path.endsWith(".pc2c", Qt::CaseInsensitive) ? path : path + ".pc2c"));
}

void ExportPage::suggestTarget() {
    // Next to the subtitles, or the video, with the same name. Players look there.
    if (target_->text() != suggested_) return;
    const QString from = s_->subtitlePath().isEmpty() ? s_->videoPath() : s_->subtitlePath();
    const QFileInfo f(from);
    suggested_ = from.isEmpty() ? QString() : QDir::toNativeSeparators(f.path() + "/" + f.completeBaseName() + ".pc2c");
    target_->setText(suggested_);
}

Compiled ExportPage::runCheck() {
    Compiled result = pc2::compile(s_->source());
    int errors = 0;
    for (const Diagnostic& d : result.report.items) errors += d.isError();
    list_->show(result.report.items, "The file follows the PC2 1.0 specification.");
    summary_->setText(QString("Full check: %1 error(s), %2 warning(s).%3").arg(errors)
                          .arg(int(result.report.items.size()) - errors)
                          .arg(errors ? " The file cannot be compiled until the errors are corrected." : ""));
    return result;
}

bool ExportPage::compile() {
    const Compiled result = runCheck();
    if (!result.data) {
        QMessageBox::warning(this, "Compile", "The file has errors, so nothing was written.\nSee the list for details.");
        return false;
    }
    if (target_->text().trimmed().isEmpty()) {
        const QString f = QFileDialog::getSaveFileName(this, "Compiled File", {}, "Compiled PC2 subtitles (*.pc2c)");
        if (f.isEmpty()) return false;
        setTarget(f);
    }
    const QFileInfo out(QDir::fromNativeSeparators(target_->text().trimmed()));
    const QString source = out.path() + "/" + out.completeBaseName() + ".pc2";
    if (out.suffix().compare("pc2c", Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, "Compile", "The compiled file's name must end in .pc2c.");
        return false;
    }
    // Ask before replacing files this session did not write.
    QStringList replaced;
    if (out.exists() && !property("wrote").toStringList().contains(out.filePath())) replaced << out.filePath();
    if (source_->isChecked() && QFileInfo::exists(source) && QFileInfo(source) != QFileInfo(s_->subtitlePath())) replaced << source;
    if (!replaced.isEmpty()
        && QMessageBox::question(this, "Compile", "Replace the existing file(s)?\n\n" + QDir::toNativeSeparators(replaced.join("\n")))
               != QMessageBox::Yes)
        return false;
    QSaveFile f(out.filePath());
    if (!f.open(QIODevice::WriteOnly) || f.write(result.data->data(), qint64(result.data->size())) != qint64(result.data->size())
        || !f.commit()) {
        QMessageBox::critical(this, "Compile", "Cannot write " + QDir::toNativeSeparators(out.filePath()) + ": " + f.errorString());
        return false;
    }
    setProperty("wrote", property("wrote").toStringList() << out.filePath());
    QString done = "Written: " + QDir::toNativeSeparators(out.filePath()) + QString(" (%1 bytes)").arg(result.data->size());
    if (source_->isChecked()) {
        const QString e = s_->save(source);
        if (!e.isEmpty()) {
            QMessageBox::critical(this, "Compile", e);
            return false;
        }
        done += "\nWritten: " + QDir::toNativeSeparators(source);
        emit savedSource();
    }
    summary_->setText(summary_->text() + "\n" + done);
    return true;
}
