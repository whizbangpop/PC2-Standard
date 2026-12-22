// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// Small controls used in several places.
#pragma once
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QTreeWidget>
#include <QWidget>

#include "session.h"

class QLabel;
class QPushButton;
class QSlider;
class QToolButton;

QIcon swatch(uint32_t colour);
QString timeText(qint64 ms);

// HH:MM:SS.mmm, stepping by a tenth of a second (Page Up/Down: one second).
class TimeEdit : public QAbstractSpinBox {
    Q_OBJECT
public:
    explicit TimeEdit(QWidget* parent = nullptr);
    qint64 time() const { return time_; }
    void setTime(qint64 ms);
    bool isValid() const;
    QSize sizeHint() const override;
signals:
    void timeChanged(qint64 ms);
protected:
    void stepBy(int steps) override;
    StepEnabled stepEnabled() const override { return StepUpEnabled | StepDownEnabled; }
private:
    qint64 time_ = 0;
};

// The eight named colours, plus any other through the system colour dialog.
class ColourBox : public QComboBox {
    Q_OBJECT
public:
    explicit ColourBox(QWidget* parent = nullptr);
    QString colour() const { return colour_; }
    void setColour(const QString& value);     // "" shows nothing chosen
signals:
    void colourChanged(const QString& value); // by the user
private:
    void pick(int index);
    QString colour_;
};

// Errors and warnings.
class DiagnosticList : public QTreeWidget {
    Q_OBJECT
public:
    explicit DiagnosticList(bool lines, QWidget* parent = nullptr);
    void show(const std::vector<pc2::Diagnostic>& items, const QString& whenEmpty);
private:
    bool lines_;
};

// The whole video as a bar, with its scenes and the current scene's subtitles.
class Timeline : public QWidget {
    Q_OBJECT
public:
    explicit Timeline(Session* session, QWidget* parent = nullptr);
    QSize sizeHint() const override { return {400, 30}; }
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    Session* s_;
};

// Timeline and playback buttons.
class Transport : public QWidget {
    Q_OBJECT
public:
    explicit Transport(Session* session, QWidget* parent = nullptr);
    void addShortcuts(QWidget* page);         // Space, arrows, comma and full stop
private:
    Session* s_;
    QToolButton* play_;
    QLabel* time_;
};
