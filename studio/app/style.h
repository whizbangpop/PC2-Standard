// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QApplication>
#include <QPalette>
#include <QStyleFactory>

// Light grey controls with soft shading and blue highlights, the same on every system.
inline void applyStyle() {
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    const QColor face(240, 240, 240), ink(0, 0, 0), grey(131, 131, 131);
    QPalette p(QColor(236, 236, 236), face);
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, QColor(246, 249, 252));
    p.setColor(QPalette::Highlight, QColor(51, 153, 255));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, QColor(255, 255, 240));
    p.setColor(QPalette::PlaceholderText, grey);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
        p.setColor(role, ink);
        p.setColor(QPalette::Disabled, role, grey);
    }
    p.setColor(QPalette::Disabled, QPalette::Base, QColor(244, 244, 244));
    QApplication::setPalette(p);
    qApp->setStyleSheet(R"(
        QMenuBar { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:0.5 #e9eef6, stop:0.51 #dce4f1, stop:1 #e3e9f4);
                   border-bottom: 1px solid #b6bccc; }
        QMenuBar::item { padding: 3px 8px; background: transparent; }
        QMenuBar::item:selected { background: #cfe3f7; border: 1px solid #8fb4dc; border-radius: 2px; }
        QToolBar { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #fafcfd, stop:0.5 #e6f0fa, stop:0.51 #dce6f4, stop:1 #ddeaf7);
                   border: 0; border-bottom: 1px solid #a0afc3; padding: 2px; spacing: 2px; }

        QPushButton, QToolButton {
            border: 1px solid #8a8a8a; border-radius: 3px; color: black;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f4f4f4, stop:0.48 #ececec, stop:0.5 #dedede, stop:1 #d2d2d2); }
        QPushButton { padding: 3px 10px; min-width: 52px; min-height: 16px; }
        QToolButton { padding: 2px 5px; min-height: 17px; }
        QPushButton:default { border-color: #3c7fb1; }
        QPushButton:hover, QToolButton:hover {
            border-color: #3c7fb1;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #eaf6fd, stop:0.48 #d9f0fc, stop:0.5 #bee6fd, stop:1 #a7d9f5); }
        QPushButton:pressed, QPushButton:checked, QToolButton:pressed {
            border-color: #2c628b;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #e5f4fc, stop:0.48 #c4e5f6, stop:0.5 #98d1ef, stop:1 #7ebfe2); }
        QPushButton:focus { border-color: #3c7fb1; }
        QPushButton:disabled, QToolButton:disabled { border-color: #c4c4c4; background: #f4f4f4; color: #838383; }
        QToolBar QToolButton { border-color: transparent; background: transparent; }
        QToolBar QToolButton:hover { border-color: #8fb4dc; background: #e4f0fc; }

        QTabWidget::pane { border: 1px solid #a5abb5; background: #fcfcfc; top: -1px; }
        QTabBar::tab { border: 1px solid #a5abb5; padding: 4px 14px; margin-top: 2px;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f3f3f3, stop:0.48 #ececec, stop:0.5 #dedede, stop:1 #d2d2d2); }
        QTabBar::tab:!first { margin-left: -1px; }
        QTabBar::tab:hover:!selected { border-color: #3c7fb1;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #eaf6fd, stop:0.48 #d9f0fc, stop:0.5 #bee6fd, stop:1 #a7d9f5); }
        QTabBar::tab:selected { background: #fcfcfc; border-bottom-color: #fcfcfc; margin-top: 0; }

        QGroupBox { border: 1px solid #d0d7e0; border-radius: 4px; margin-top: 8px; padding-top: 7px; }
        QGroupBox::title { subcontrol-origin: margin; left: 9px; padding: 0 3px; color: #003399; }

        QTreeWidget, QListWidget, QTableWidget { border: 1px solid #a0a8b4; selection-color: black; outline: 0; }
        QTreeWidget::item, QListWidget::item { border: 1px solid transparent; padding: 1px; }
        QTreeWidget::item:hover, QListWidget::item:hover { background: #edf5fd; }
        QTreeWidget::item:selected, QListWidget::item:selected {
            color: black; border-top-color: #7da2ce; border-bottom-color: #7da2ce;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #dcebfc, stop:1 #c1dbfc); }
        QHeaderView::section { border: 0; border-right: 1px solid #dfe5ec; border-bottom: 1px solid #d5dbe3; padding: 3px 6px;
            color: #4c607a; background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:0.5 #ffffff, stop:0.51 #f5f7f9, stop:1 #f0f3f6); }
        QStatusBar { background: #f0f0f0; border-top: 1px solid #d0d0d0; }
        QStatusBar::item { border: 0; }
        QStatusBar QLabel { padding: 0 10px; border-left: 1px solid #c8c8c8; }
        QToolTip { border: 1px solid #767676; }
    )");
}
