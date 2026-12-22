// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QToolBar>

#include "pages.h"
#include "unicode.h"

using namespace pc2;

namespace {
const char* const kVideos = "Video files (*.mp4 *.m4v *.mkv *.avi *.mov *.webm *.wmv *.flv *.mpg *.mpeg *.ts *.m2ts *.ogv *.3gp);;All files (*)";
const char* const kSubtitles = "PC2 subtitles (*.pc2)";
}  // namespace

MainWindow::MainWindow() {
    setAcceptDrops(true);
    if (const QString e = session_.startNew(); !e.isEmpty()) report(e);

    auto icon = [this](QStyle::StandardPixmap p) { return style()->standardIcon(p); };
    QMenu* file = menuBar()->addMenu("&File");
    QAction* video = file->addAction(icon(QStyle::SP_DialogOpenButton), "Open &Video...");
    video->setShortcut(QKeySequence::Open);
    QAction* subtitles = file->addAction(icon(QStyle::SP_FileIcon), "Open &Subtitles...");
    subtitles->setShortcut(QKeySequence("Ctrl+Shift+O"));
    file->addSeparator();
    QAction* saveAction = file->addAction(icon(QStyle::SP_DialogSaveButton), "&Save Subtitles");
    saveAction->setShortcut(QKeySequence::Save);
    QAction* saveAs = file->addAction("Save Subtitles &As...");
    saveAs->setShortcut(QKeySequence("Ctrl+Shift+S"));
    file->addSeparator();
    QAction* quit = file->addAction("E&xit");
    quit->setShortcut(QKeySequence::Quit);
    QMenu* view = menuBar()->addMenu("&View");
    QMenu* help = menuBar()->addMenu("&Help");
    QAction* keys = help->addAction("&Keyboard...");
    QAction* about = help->addAction("&About PC2 Studio...");

    QToolBar* bar = addToolBar("Main");
    bar->setMovable(false);
    bar->setContextMenuPolicy(Qt::PreventContextMenu);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->setIconSize({16, 16});
    bar->addActions({video, subtitles, saveAction});

    tabs_ = new QTabWidget;
    tabs_->setObjectName("tabs");
    home_ = new HomePage(&session_);
    workspace_ = new WorkspacePage(&session_);
    export_ = new ExportPage(&session_);
    tabs_->addTab(home_, "Home");
    tabs_->addTab(workspace_, "Workspace");
    tabs_->addTab(new MetadataPage(&session_), "Metadata");
    tabs_->addTab(export_, "Render / Export");
    setCentralWidget(tabs_);
    connect(tabs_, &QTabWidget::currentChanged, this, [this] { tabs_->currentWidget()->setFocus(); });
    home_->setFocus();
    for (int i = 0; i < tabs_->count(); ++i) {
        QAction* go = view->addAction(tabs_->tabText(i));
        go->setShortcut(QKeySequence(QString("Ctrl+%1").arg(i + 1)));
        connect(go, &QAction::triggered, this, [this, i] { tabs_->setCurrentIndex(i); });
    }

    sceneLabel_ = new QLabel;
    checkLabel_ = new QLabel;
    sceneLabel_->setMinimumWidth(fontMetrics().horizontalAdvance("Scene 000 of 000") + 24);
    checkLabel_->setMinimumWidth(fontMetrics().horizontalAdvance("This scene: 00 error(s), 00 warning(s)") + 24);
    statusBar()->addPermanentWidget(sceneLabel_);
    statusBar()->addPermanentWidget(checkLabel_);

    auto chooseVideo = [this] {
        QSettings set;
        const QString f = QFileDialog::getOpenFileName(this, "Open Video", set.value("folder").toString(), kVideos);
        if (!f.isEmpty()) openVideo(f);
    };
    auto chooseSubtitles = [this] {
        QSettings set;
        const QString f = QFileDialog::getOpenFileName(this, "Open Subtitles", set.value("folder").toString(), kSubtitles);
        if (!f.isEmpty()) openSubtitles(f);
    };
    connect(video, &QAction::triggered, this, chooseVideo);
    connect(subtitles, &QAction::triggered, this, chooseSubtitles);
    connect(home_, &HomePage::openVideo, this, chooseVideo);
    connect(home_, &HomePage::openSubtitles, this, chooseSubtitles);
    connect(home_, &HomePage::openRecent, this, &MainWindow::openAny);
    connect(saveAction, &QAction::triggered, this, [this] { save(false); });
    connect(saveAs, &QAction::triggered, this, [this] { save(true); });
    connect(quit, &QAction::triggered, this, &QWidget::close);
    connect(keys, &QAction::triggered, this, [this] {
        QMessageBox::information(this, "Keyboard",
            "Space\tPlay or pause\nLeft, Right\tBack or forward one second\n, and .\tBack or forward one frame\n"
            "Ctrl+1 to 4\tSwitch tabs\nCtrl+S\tSave the subtitles\nCtrl+Enter\tOK in the subtitle window");
    });
    connect(about, &QAction::triggered, this, [this] {
        QMessageBox::about(this, "About PC2 Studio",
            QString("PC2 Studio %1\n\nEditor and compiler for PC2 1.0 (Predictable Closed Captions).\n"
                    "Copyright 2026 whxpop. Apache License 2.0.\n\nUnicode %2, Qt %3.")
                .arg(QApplication::applicationVersion(), unicodeVersion(), qVersion()));
    });
    connect(export_, &ExportPage::goTo, this, [this](int scene, int cue) {
        tabs_->setCurrentIndex(scene < 0 ? 2 : 1);
        if (scene >= 0) session_.selectScene(scene);
        if (cue >= 0) workspace_->select(cue);
    });
    connect(export_, &ExportPage::savedSource, this, [this] { remember(session_.subtitlePath()); });
    connect(&session_, &Session::failed, this, &MainWindow::report);
    connect(&session_.player, &Player::failed, this, [this](const QString& e) {
        report("The video cannot be played.\n" + e);
    });
    for (auto signal : {&Session::stateChanged, &Session::scenesChanged, &Session::sceneChanged})
        connect(&session_, signal, this, &MainWindow::showState);

    QSettings set;
    resize(1180, 760);
    restoreGeometry(set.value("window").toByteArray());
    home_->setRecent(set.value("recent").toStringList());
    showState();
}

void MainWindow::report(const QString& problem) { QMessageBox::warning(this, "PC2 Studio", problem); }

void MainWindow::showState() {
    const QString file = session_.subtitlePath().isEmpty() ? "Untitled" : QFileInfo(session_.subtitlePath()).fileName();
    setWindowTitle(file + "[*] - PC2 Studio");
    setWindowModified(session_.isModified());
    const int n = int(session_.scenes().size());
    sceneLabel_->setText(n ? QString("Scene %1 of %2").arg(session_.current() + 1).arg(n) : "No scenes");
    int errors = 0, warnings = 0;
    for (const Diagnostic& d : session_.check().report.items) (d.isError() ? errors : warnings)++;
    checkLabel_->setText(QString("This scene: %1 error(s), %2 warning(s)").arg(errors).arg(warnings));
}

void MainWindow::remember(const QString& path) {
    QSettings set;
    QStringList list = set.value("recent").toStringList();
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 12) list.removeLast();
    set.setValue("recent", list);
    set.setValue("folder", QFileInfo(path).path());
    home_->setRecent(list);
}

bool MainWindow::save(bool as) {
    QString path = session_.subtitlePath();
    if (as || path.isEmpty()) {
        QString start = path;
        if (start.isEmpty() && !session_.videoPath().isEmpty()) {
            const QFileInfo v(session_.videoPath());
            start = v.path() + "/" + v.completeBaseName() + ".pc2";
        }
        path = QFileDialog::getSaveFileName(this, "Save Subtitles", start, kSubtitles);
        if (path.isEmpty()) return false;
        if (!path.endsWith(".pc2", Qt::CaseInsensitive)) path += ".pc2";
    }
    if (const QString e = session_.save(path); !e.isEmpty()) {
        report(e);
        return false;
    }
    remember(path);
    // SPEC 1.5: an editor that saves runs the compiler's checks and shows the result.
    const Compiled full = compile(session_.source());
    int errors = 0;
    for (const Diagnostic& d : full.report.items) errors += d.isError();
    statusBar()->showMessage(QString("Saved %1. Full check: %2 error(s), %3 warning(s).")
                                 .arg(QFileInfo(path).fileName()).arg(errors).arg(int(full.report.items.size()) - errors), 15000);
    return true;
}

bool MainWindow::maybeSave() {
    if (!session_.isModified()) return true;
    const auto answer = QMessageBox::warning(this, "PC2 Studio", "The subtitles have been changed. Save them?",
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save(false));
}

void MainWindow::openVideo(const QString& path) {
    // Subtitles opened without a video are for this one. Otherwise it is new work.
    const bool keep = session_.videoPath().isEmpty() && !session_.scenes().empty();
    if (!keep) {
        if (!maybeSave()) return;
        const QFileInfo v(path);
        const QString beside = v.path() + "/" + v.completeBaseName() + ".pc2";
        QString e;
        bool opened = false;
        if (QFileInfo::exists(beside)
            && QMessageBox::question(this, "Open Video", "There are subtitles for this video:\n\n"
                                         + QDir::toNativeSeparators(beside) + "\n\nOpen them as well?") == QMessageBox::Yes) {
            e = session_.openSubtitles(beside);
            opened = e.isEmpty();
            if (!opened) report(e);
        }
        if (!opened && !(e = session_.startNew()).isEmpty()) report(e);
    }
    session_.openVideo(path);
    remember(path);
}

void MainWindow::openSubtitles(const QString& path) {
    if (!maybeSave()) return;
    if (const QString e = session_.openSubtitles(path); !e.isEmpty()) {
        report(e);
        return;
    }
    remember(path);
}

void MainWindow::openAny(const QString& path) {
    if (!QFileInfo::exists(path)) report("The file no longer exists:\n" + QDir::toNativeSeparators(path));
    else if (path.endsWith(".pc2", Qt::CaseInsensitive)) openSubtitles(path);
    else openVideo(path);
}

void MainWindow::offerRecovery() {
    for (const Session::Leftover& l : Session::leftovers()) {
        QMessageBox box(QMessageBox::Question, "Recover Work",
                        "PC2 Studio did not close properly. Unsaved work was found:\n\n" + l.title, QMessageBox::NoButton, this);
        QAbstractButton* recover = box.addButton("Recover", QMessageBox::AcceptRole);
        QAbstractButton* remove = box.addButton("Delete It", QMessageBox::DestructiveRole);
        box.addButton("Ask Me Later", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == remove) Session::discard(l.path);
        if (box.clickedButton() != recover) continue;
        if (const QString e = session_.recover(l.path); !e.isEmpty()) {
            report(e);
            session_.startNew();
            continue;
        }
        tabs_->setCurrentIndex(1);
        return;
    }
}

void MainWindow::closeEvent(QCloseEvent* e) {
    session_.player.setPlaying(false);
    if (!maybeSave()) {
        e->ignore();
        return;
    }
    QSettings().setValue("window", saveGeometry());
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() && e->mimeData()->urls().size() == 1 && e->mimeData()->urls()[0].isLocalFile()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) { openAny(e->mimeData()->urls()[0].toLocalFile()); }
