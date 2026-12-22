// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QDialog>
#include <QTimer>

#include "session.h"

class Canvas;
class ColourBox;
class DiagnosticList;
class TimeEdit;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

// Adds or edits one subtitle. Every change is tried against the current scene
// straight away; OK is only available when it introduces no errors.
class CueDialog : public QDialog {
    Q_OBJECT
public:
    CueDialog(Session* session, const QString& region, qint64 start, QWidget* parent = nullptr);   // new
    CueDialog(Session* session, int cue, QWidget* parent = nullptr);                               // existing
    int savedIndex() const { return saved_; }

    void accept() override;
    void done(int result) override;

private:
    CueDialog(Session* session, int cue, const pc2::Cue& start, QWidget* parent);
    void build();
    void fillSpeakers();
    QString speaker() const;
    void speakerPicked();
    void loadColour();               // the scene's chosen colour for this speaker, if any
    void setCustom(bool on);
    void dragTo(int x, int y);
    void check();
    void showResult();
    void playSubtitle();

    Session* s_;
    pc2::Edit edit_;
    pc2::EditResult result_;
    bool loading_ = true;
    int saved_ = -1;
    qint64 stopAt_ = -1;             // while playing just this subtitle
    QString colourSpeaker_;
    QTimer seek_;

    Canvas* canvas_;
    QComboBox *speaker_, *region_, *align_;
    QLineEdit* name_;
    TimeEdit *start_, *stop_;
    QLabel *length_, *colourStatus_, *positionStatus_;
    QPlainTextEdit* text_;
    QPushButton *advancedButton_, *ok_, *play_;
    QGroupBox* advanced_;
    QCheckBox *colourOn_, *positionOn_;
    ColourBox* colour_;
    QSpinBox *x_, *y_, *columns_;
    DiagnosticList* list_;
};
