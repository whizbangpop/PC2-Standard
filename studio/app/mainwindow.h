// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QMainWindow>

#include "session.h"

class ExportPage;
class HomePage;
class QLabel;
class QTabWidget;
class WorkspacePage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openVideo(const QString& path);
    void openSubtitles(const QString& path);
    void openAny(const QString& path);
    void offerRecovery();
    Session& session() { return session_; }

protected:
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    bool maybeSave();          // false if the user cancelled
    bool save(bool as);
    void remember(const QString& path);
    void showState();
    void report(const QString& problem);

    Session session_;
    QTabWidget* tabs_;
    HomePage* home_;
    WorkspacePage* workspace_;
    ExportPage* export_;
    QLabel *sceneLabel_, *checkLabel_;
};
