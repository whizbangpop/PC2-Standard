// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// The four tabs of the main window.
#pragma once
#include <QWidget>

#include "session.h"

class Canvas;
class DiagnosticList;
class PropForm;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTreeWidget;
class ColourBox;

class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(Session* session, QWidget* parent = nullptr);
    void setRecent(const QStringList& files);
signals:
    void openVideo();
    void openSubtitles();
    void openRecent(const QString& path);
private:
    Session* s_;
    QListWidget* recent_;
    QLabel *video_, *subtitles_;
};

class WorkspacePage : public QWidget {
    Q_OBJECT
public:
    explicit WorkspacePage(Session* session, QWidget* parent = nullptr);
    void addAt(const QString& region, qint64 time);
    void edit(int cue);
    void select(int cue);
private:
    void showScenes();
    void showCues();
    void remove(int cue);
    void newScene();
    int selected() const;

    Session* s_;
    Canvas* canvas_;
    QTreeWidget *scenes_, *cues_;
    DiagnosticList* checks_;
    bool filling_ = false;
};

class MetadataPage : public QWidget {
    Q_OBJECT
public:
    explicit MetadataPage(Session* session, QWidget* parent = nullptr);
private:
    QWidget* generalTab();
    QWidget* charactersTab();
    QWidget* regionsTab();
    void refresh();
    void showBlock(bool region);
    void addBlock(bool region);
    void removeBlock(bool region);
    void renameBlock(bool region);
    void changePalette(int from, int to);     // or remove it
    void storePalette(const std::vector<uint32_t>& colours);

    Session* s_;
    bool filling_ = false;
    PropForm *general_, *character_, *region_;
    QListWidget *palette_, *characters_, *regions_;
    QLineEdit *characterName_, *regionName_;
    Canvas* map_;
    DiagnosticList* checks_;
};

class ExportPage : public QWidget {
    Q_OBJECT
public:
    explicit ExportPage(Session* session, QWidget* parent = nullptr);
    bool compile();
    void setTarget(const QString& path);
signals:
    void goTo(int scene, int cue);
    void savedSource();
private:
    pc2::Compiled runCheck();
    void suggestTarget();

    Session* s_;
    QLineEdit* target_;
    QCheckBox* source_;
    QLabel* summary_;
    DiagnosticList* list_;
    QString suggested_;
};
