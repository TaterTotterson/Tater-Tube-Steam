#include <QTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

class RomDownloadUiTest : public QObject {
    Q_OBJECT
private slots:
    void rendersProgressAtHandheldAndDesktopSizes() {
        QQmlEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors) warnings.append(error.toString());
        });
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(
            TATER_TUBE_TEST_APP_ROOT "/modules/retro/views/RomDownloadScreen.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QScopedPointer<QObject> object(component.create());
        auto *panel = qobject_cast<QQuickItem *>(object.data());
        QVERIFY(panel);
        panel->setProperty("gameTitle", "SUPER MARIO 64 (USA)");
        panel->setProperty("downloading", true);
        panel->setProperty("total", 64 * 1024 * 1024);
        panel->setProperty("received", 24 * 1024 * 1024);
        panel->setProperty("speed", 2 * 1024 * 1024);
        QCOMPARE(panel->property("fraction").toDouble(), 0.375);
        QQuickWindow window;
        window.setColor(QColor("#101619"));
        panel->setParentItem(window.contentItem());
        for (const QSize size : {QSize(640, 480), QSize(1280, 800)}) {
            window.resize(size);
            panel->setSize(QSizeF(size.width() * 0.78, size.height() * 0.49));
            panel->setPosition(QPointF(size.width() * 0.11, size.height() * 0.33));
            window.show();
            QTest::qWait(100);
            const auto frame = window.grabWindow();
            QVERIFY(!frame.isNull());
            if (size.width() == 640 && !qEnvironmentVariable("TATER_DOWNLOAD_PREVIEW").isEmpty())
                QVERIFY(frame.save(qEnvironmentVariable("TATER_DOWNLOAD_PREVIEW")));
        }
        panel->setProperty("total", 0);
        QCOMPARE(panel->property("fraction").toDouble(), 0.0);
        panel->setProperty("total", 10);
        panel->setProperty("received", 20);
        QCOMPARE(panel->property("fraction").toDouble(), 1.0);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }
};
QTEST_MAIN(RomDownloadUiTest)
#include "RomDownloadUiTest.moc"
