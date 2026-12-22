// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include <QApplication>
#include <QTimer>

#include "mainwindow.h"
#include "style.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("whxpop");
    QApplication::setApplicationName("PC2 Studio");
    QApplication::setApplicationVersion(PC2_STUDIO_VERSION);
    applyStyle();
    MainWindow window;
    window.show();
    QTimer::singleShot(0, &window, [&window] {
        window.offerRecovery();
        const QStringList files = QApplication::arguments().mid(1);
        for (const QString& f : files) window.openAny(f);
    });
    return QApplication::exec();
}
