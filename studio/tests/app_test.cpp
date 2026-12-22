// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// Drives the real windows. Set PC2_SHOTS to a folder to keep pictures of them.
// The video tests need the ffmpeg command, and are skipped without it.
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

#include "canvas.h"
#include "cuedialog.h"
#include "mainwindow.h"
#include "style.h"
#include "widgets.h"

using namespace pc2;

class AppTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    std::unique_ptr<MainWindow> w_;

    Session& s() { return w_->session(); }
    Canvas* canvas() { return w_->findChild<Canvas*>("workspaceCanvas"); }
    void tab(int i) { w_->findChild<QTabWidget*>("tabs")->setCurrentIndex(i); }

    static void shot(QWidget* w, const QString& name) {
        const QString to = qEnvironmentVariable("PC2_SHOTS");
        if (!to.isEmpty()) w->grab().save(to + "/" + name + ".png");
    }
    static QPoint at(Canvas* c, int x, int y) {
        const QRectF p = c->picture();
        return (p.topLeft() + QPointF(p.width() * x / kFull, p.height() * y / kFull)).toPoint();
    }
    // Runs `action`, and `use` on the subtitle window that it opens.
    void inDialog(const std::function<void()>& action, const std::function<void(CueDialog*)>& use) {
        bool ran = false;
        QTimer::singleShot(50, this, [&] {
            auto* d = qobject_cast<CueDialog*>(QApplication::activeModalWidget());
            if (d) {
                ran = true;
                use(d);
            }
            if (QApplication::activeModalWidget()) static_cast<QDialog*>(QApplication::activeModalWidget())->reject();
        });
        action();
        QVERIFY2(ran, "the subtitle window did not open");
    }
    void click(int x, int y) { QTest::mouseClick(canvas(), Qt::LeftButton, {}, at(canvas(), x, y)); }
    static void pick(QComboBox* c, int i) { c->setCurrentIndex(i); emit c->activated(i); }
    static void fill(CueDialog* d, const QString& name, const QString& text) {
        auto* who = d->findChild<QComboBox*>("speaker");
        const int i = who->findData(name);
        pick(who, i >= 0 ? i : who->findText("Other (type a name)"));
        if (i < 0) {
            d->findChild<QLineEdit*>("name")->clear();
            QTest::keyClicks(d->findChild<QLineEdit*>("name"), name);
        }
        d->findChild<QPlainTextEdit*>("text")->setPlainText(text);
    }
    static QPushButton* ok(CueDialog* d) { return d->findChild<QPushButton*>("ok"); }
    static QByteArray read(const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("whxpop");
        QCoreApplication::setApplicationName("PC2 Studio Test");
        QSettings().clear();
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/working").removeRecursively();
        applyStyle();
    }
    void init() {
        w_ = std::make_unique<MainWindow>();
        w_->resize(1180, 760);
        w_->show();
        tab(1);
        QVERIFY(QTest::qWaitForWindowExposed(w_.get()));
    }
    void cleanup() { w_.reset(); }

    void regionsUnderThePointer() {
        const Context& c = s().context();
        const struct { int x, y; const char* want; } points[] = {
            {5000, 9000, "bottom"}, {4500, 8000, "bottom"}, {2000, 9000, "bottom-left"}, {600, 9400, "bottom-left"},
            {8000, 8000, "bottom-right"}, {5000, 1000, "top"}, {1000, 1000, "top-left"}, {9900, 100, "top-right"},
            {2000, 5000, "left"}, {8000, 5000, "right"}, {4800, 5000, "left"}, {5200, 5000, "right"}};
        for (const auto& p : points) QCOMPARE(Canvas::regionAt(c, QPointF(p.x, p.y), true), QString(p.want));
        QCOMPARE(Canvas::regionAt(c, {-1, 50}, true), QString());
    }

    void clickAddsASubtitle() {
        s().player.seek(5000);
        inDialog([&] { click(2000, 8500); }, [&](CueDialog* d) {
            QCOMPARE(d->findChild<QComboBox*>("region")->currentText(), QString("bottom-left"));
            QCOMPARE(d->findChild<TimeEdit*>("start")->time(), 5000);
            QVERIFY(!ok(d)->isEnabled());                       // no text yet
            fill(d, "Porter 1", "Mind your backs!");
            QVERIFY(ok(d)->isEnabled());
            shot(d, "dialog");
            QTest::mouseClick(ok(d), Qt::LeftButton);
        });
        QCOMPARE(s().scene().cues.size(), size_t(1));
        QCOMPARE(s().scene().cues[0].speaker, std::string("Porter 1"));
        QVERIFY(s().isModified() && s().subtitlePath().isEmpty());
        // The change is in the temporary file already.
        QVERIFY(read(s().workPath()).contains("| Porter 1 | bottom-left | Mind your backs!"));
        // Cancelling changes nothing.
        inDialog([&] { click(5000, 1000); }, [&](CueDialog* d) { fill(d, "Ann", "No"); });
        QCOMPARE(s().scene().cues.size(), size_t(1));
    }

    void colourOverride() {
        w_->openSubtitles(QString(EXAMPLES) + "/02-overlapping-speech.pc2");
        s().player.seek(8000);
        inDialog([&] { click(5000, 1000); }, [&](CueDialog* d) {
            fill(d, "Porter 1", "Hello");
            QTest::mouseClick(d->findChild<QPushButton*>("advanced"), Qt::LeftButton);
            d->findChild<QCheckBox*>("colourOn")->click();
            auto* colour = d->findChild<ColourBox*>("colour");
            auto* status = d->findChild<QLabel*>("colourStatus");
            auto set = [&](const QString& v) { colour->setColour(v); emit colour->colourChanged(v); };
            set("green");
            QVERIFY2(status->text().startsWith("Allowed. "), qPrintable(status->text()));
            set("yellow");                                      // Mara's own colour
            QVERIFY2(status->text().startsWith("Allowed, with") && status->text().contains("W201"), qPrintable(status->text()));
            shot(d, "dialog-colour");
            set("#000040");
            QVERIFY(status->text().contains("W204"));
            set("nonsense");
            QVERIFY(status->text().startsWith("NOT ALLOWED") && !ok(d)->isEnabled());
            set("green");
            pick(d->findChild<QComboBox*>("speaker"), d->findChild<QComboBox*>("speaker")->findData("@sfx"));
            d->findChild<QCheckBox*>("colourOn")->setChecked(true);
            QVERIFY2(status->text().startsWith("NOT ALLOWED") && !ok(d)->isEnabled(), qPrintable(status->text()));
            fill(d, "Porter 1", "Hello");
            d->findChild<QCheckBox*>("colourOn")->setChecked(true);
            set("green");
            QVERIFY(ok(d)->isEnabled());
            ok(d)->click();
        });
        QVERIFY(s().source().find("colour Porter 1: green") != std::string::npos);
    }

    void dragToANewPosition() {
        s().player.seek(1000);
        inDialog([&] { click(5000, 9000); }, [&](CueDialog* d) {
            fill(d, "Sign", "Fresh fish");
            auto* c = d->findChild<Canvas*>();
            const QPoint from = at(c, 5000, 9300);
            auto drag = [&](QPoint a, QPoint b) {
                QTest::mousePress(c, Qt::LeftButton, {}, a);
                QMouseEvent move(QEvent::MouseMove, b, c->mapToGlobal(b), Qt::NoButton, Qt::LeftButton, {});
                QApplication::sendEvent(c, &move);
                QTest::mouseRelease(c, Qt::LeftButton, {}, b);
            };
            auto* status = d->findChild<QLabel*>("positionStatus");
            drag(from, at(c, 4000, 5000));
            QVERIFY(d->findChild<QCheckBox*>("positionOn")->isChecked());
            QVERIFY2(status->text().contains("new region 'custom-1'"), qPrintable(status->text()));
            shot(d, "dialog-position");
            drag(at(c, 4000, 5000), from + QPoint(2, -2));      // near its old place: snaps back
            QVERIFY2(status->text().contains("'bottom' already covers"), qPrintable(status->text()));
            drag(from, at(c, 4000, 5000));
            ok(d)->click();
        });
        QCOMPARE(s().meta().regions.size(), size_t(1));
        QCOMPARE(s().scene().cues[0].region, std::string("custom-1"));
        QVERIFY(!s().check().report.hasErrors());
        s().deleteCue(0);                                       // takes its region with it
        QVERIFY(s().meta().regions.empty());
    }

    void checksAreForTheCurrentScene() {
        w_->openSubtitles(QString(EXAMPLES) + "/02-overlapping-speech.pc2");
        QCOMPARE(s().scenes().size(), size_t(2));
        QCOMPARE(s().scene().cues.size(), size_t(7));
        s().player.seek(25500);                                 // moving into a scene loads it
        QCOMPARE(s().current(), 1);
        QCOMPARE(s().scene().cues.size(), size_t(2));
        Edit e;
        e.cue.speaker = "Mara"; e.cue.region = "top"; e.cue.text = "Too early"; e.cue.start = 17000; e.cue.stop = 26000;
        EditResult r = s().tryEdit(e);
        QVERIFY(!r.legal);
        QCOMPARE(r.introduced[0].code, std::string("E102"));
        shot(w_.get(), "workspace-scene2");
    }

    void scenesAreSplitAtTheCut() {
        w_->openSubtitles(QString(EXAMPLES) + "/02-overlapping-speech.pc2");
        s().player.seek(12000);
        QCOMPARE(s().cuesAcross(12000), 2);
        s().addScene(12000, "Later", true);
        QCOMPARE(s().scenes().size(), size_t(3));
        QCOMPARE(s().scene().name, std::string("Later"));
        QCOMPARE(s().scene().cues.size(), size_t(2));
        QVERIFY(compile(s().source()).data.has_value());
        s().renameCharacter("Mara", "Marla");
        QVERIFY(s().source().find("Mara ") == std::string::npos);
        QVERIFY(compile(s().source()).data.has_value());
    }

    void theSubtitleFileIsOnlyWrittenBySaving() {
        const QString file = dir_.filePath("a.pc2");
        QVERIFY(QFile::copy(QString(EXAMPLES) + "/01-minimal.pc2", file));
        const QByteArray before = read(file);
        w_->openSubtitles(file);
        s().renameScene("Changed");
        QVERIFY(s().isModified());
        QCOMPARE(read(file), before);
        const QString work = s().workPath();
        QVERIFY(read(work).contains("scene Changed"));
        QCOMPARE(s().save(file), QString());
        QVERIFY(read(file).contains("scene Changed") && !read(file).contains("pc2studio"));
        QVERIFY(!s().isModified());
        w_.reset();
        QVERIFY(!QFile::exists(work));                          // nothing is left behind
    }

    void workIsRecoveredAfterACrash() {
        s().renameScene("x");
        s().addScene(0, "Lost scene", false);
        const QString work = s().workPath(), copy = QFileInfo(work).path() + "/crashed.pc2work";
        QVERIFY(QFile::copy(work, copy));                       // as if this window had been killed
        const auto found = Session::leftovers();
        QCOMPARE(found.size(), 1);                              // not the one still in use
        QCOMPARE(s().recover(found[0].path), QString());
        QCOMPARE(s().scene().name, std::string("Lost scene"));
        QVERIFY(s().isModified());
        QVERIFY(!QFile::exists(work));
    }

    void damagedFilesAreRefused() {
        QFile f(dir_.filePath("bad.pc2"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("PC2 1.0\n[metadata]\nlanguage: en\n[subtitles]\nscene\nthis is not a subtitle\n");
        f.close();
        QVERIFY(s().openSubtitles(f.fileName()).contains("Line 6"));
        QVERIFY(QFile::exists(s().workPath()));                 // the session is still usable
    }

    void exporting() {
        const QString source = dir_.filePath("b.pc2"), out = dir_.filePath("out/b.pc2c");
        QDir(dir_.path()).mkdir("out");
        QVERIFY(QFile::copy(QString(EXAMPLES) + "/05-warnings.pc2", source));
        w_->openSubtitles(source);
        tab(3);
        w_->findChild<QLineEdit*>("target")->setText(out);
        w_->findChild<QPushButton*>("compile")->click();
        QVERIFY2(w_->findChild<QLabel*>("summary")->text().contains("0 error(s), 12 warning(s)"),
                 qPrintable(w_->findChild<QLabel*>("summary")->text()));
        // Saving sorts the subtitles, so the file is checked against its own source.
        const QByteArray saved = read(dir_.filePath("out/b.pc2"));
        QCOMPARE(read(out), QByteArray(read(QString(EXAMPLES) + "/compiled/05-warnings.pc2c")));
        QVERIFY(!saved.isEmpty());
        shot(w_.get(), "export");
        tab(2);
        for (int i = 0; i < 3; ++i) {
            w_->findChild<QTabWidget*>("metadataTabs")->setCurrentIndex(i);
            shot(w_.get(), "metadata" + QString::number(i));
        }
    }

    void withVideo_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QStringList>("codec");
        QTest::newRow("mp4") << "v.mp4" << QStringList{"-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac"};
        QTest::newRow("mkv") << "v.mkv" << QStringList{"-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac"};
        QTest::newRow("avi") << "v.avi" << QStringList{"-c:v", "mpeg4", "-c:a", "ac3"};
    }
    void withVideo() {
        QFETCH(QString, name);
        QFETCH(QStringList, codec);
        const QString file = dir_.filePath(name);
        QProcess ffmpeg;
        ffmpeg.start("ffmpeg", QStringList{"-y", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=size=640x480:rate=25:duration=6",
                                           "-f", "lavfi", "-i", "sine=duration=6"} + codec + QStringList{file});
        if (!ffmpeg.waitForFinished(30000) || ffmpeg.exitCode() != 0) {
            QVERIFY2(qEnvironmentVariableIsEmpty("PC2_REQUIRE_VIDEO"), ffmpeg.readAllStandardError().constData());
            QSKIP("ffmpeg cannot make a test video here");
        }
        w_->openVideo(file);
        QTRY_VERIFY_WITH_TIMEOUT(s().player.hasMedia() && s().player.frame().isValid(), 10000);
        QTRY_VERIFY2(qAbs(s().player.duration() - 6000) < 150, qPrintable(QString::number(s().player.duration())));
        QCOMPARE(s().context().aspectW, 4);                     // taken from the video
        QVERIFY(!s().isModified());

        // Paused: the subtitle starts exactly where the video stands.
        s().player.seek(2000);
        QTRY_COMPARE(s().player.position(), 2000);
        inDialog([&] { click(5000, 9000); }, [&](CueDialog* d) {
            QCOMPARE(d->findChild<TimeEdit*>("start")->time(), 2000);
            fill(d, "Ann", "A line of dialogue\nand another");
            QTest::qWait(300);
            shot(d, "dialog-video-" + name.right(3));
            ok(d)->click();
        });
        shot(w_.get(), "workspace-video-" + name.right(3));

        // The keyboard works as soon as a tab is opened.
        w_->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(w_.get()));
        for (int page : {0, 1}) {
            tab(page);
            QTest::keyClick(w_->focusWidget(), Qt::Key_Space);
            QTRY_VERIFY(s().player.isPlaying());
            QTest::keyClick(w_->focusWidget(), Qt::Key_Space);
            QTRY_VERIFY(!s().player.isPlaying());
        }

        // Playing: it starts at the moment of the click, and playback goes on afterwards.
        s().player.seek(3000);
        s().player.setPlaying(true);
        QTRY_VERIFY(s().player.position() > 3300);
        const qint64 before = s().player.position();
        inDialog([&] { click(2000, 5000); }, [&](CueDialog* d) {
            const qint64 start = d->findChild<TimeEdit*>("start")->time();
            QVERIFY2(start >= before && start < before + 200, qPrintable(QString("%1 %2").arg(before).arg(start)));
            QVERIFY(!s().player.isPlaying());
        });
        QVERIFY(s().player.isPlaying());
        s().player.setPlaying(false);
        tab(0);
        QTest::qWait(100);
        shot(w_.get(), "home");
    }
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    AppTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "app_test.moc"
