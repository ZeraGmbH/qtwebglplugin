#include "test_webgl.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTest>

QTEST_MAIN(test_webgl)

#define PORT 29836

void test_webgl::init()
{
    QFETCH(QString, scene);

    // cleanup() is not called when init() fails, so tear down here
    // too (start() already cleans up after itself on failure; this
    // covers any child it may have left behind).
    if (!helper.start(scene, PORT)) {
        helper.stop();
        QFAIL("WebGLTestHelper::start() failed");
    }
}

void test_webgl::cleanup()
{
    helper.stop();
}

void test_webgl::checkFunctionCount_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

void test_webgl::checkFunctionCount()
{
    QCOMPARE(helper.functions.size(), 147);
}

void test_webgl::waitForSwapBuffers_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

void test_webgl::waitForSwapBuffers()
{
    QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
    QTRY_VERIFY(helper.findSwapBuffers(spy));
}

void test_webgl::reload_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");;
}

void test_webgl::reload()
{
    for (int i = 0; i < 2; ++i) {
        QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
        QTRY_VERIFY(helper.findSwapBuffers(spy));
        QVERIFY(!QTest::currentTestFailed());
        QVERIFY(helper.reconnect());
        QVERIFY(!QTest::currentTestFailed());
    }
}

void test_webgl::update_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

void test_webgl::update()
{
    {
        QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
        QTRY_VERIFY(helper.findSwapBuffers(spy));
        QVERIFY(!QTest::currentTestFailed());
    }
    helper.sendMouseClick(0, 0, helper.currentWinId());
    {
        QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
        QTRY_VERIFY(helper.findSwapBuffers(spy));
        QVERIFY(!QTest::currentTestFailed());
    }
}

void test_webgl::checkRecordFraming_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

// Parser splits batched messages ([quint32 size][record]) as the server
// serializes them (see QWebGLWebSocketServer::serializeGlCommand).
void test_webgl::checkRecordFraming()
{
    QByteArray message;
    const auto appendRecord = [&message, this](const QString &function, bool blocking,
                                                quint32 id, const QVariantList &parameters) {
        QByteArray record;
        {
            QDataStream stream(&record, QIODevice::WriteOnly);
            stream << quint8(helper.functions.indexOf(function));
            if (blocking)
                stream << id;
            for (const auto &parameter : parameters) {
                if (parameter.type() == QVariant::Int) {
                    stream << (quint8)'i' << parameter.toInt();
                } else if (parameter.type() == QVariant::String) {
                    stream << (quint8)'s' << parameter.toString().toUtf8();
                } else {
                    QFAIL("Unsupported synthetic parameter type");
                }
            }
            stream << (quint32)0xbaadf00d;
        }
        // QDataStream on a non-empty QByteArray overwrites from the start,
        // so write the length prefix into a fresh buffer first.
        QByteArray framed;
        {
            QDataStream stream(&framed, QIODevice::WriteOnly);
            stream << quint32(record.size());
        }
        framed.append(record);
        message.append(framed);
    };

    appendRecord(QLatin1String("finish"), false, 0, {});
    appendRecord(QLatin1String("viewport"), false, 0,
                 { QVariant(int(1)), QVariant(int(2)), QVariant(int(3)), QVariant(int(4)) });
    appendRecord(QLatin1String("getError"), true, 424242, {});

    QSignalSpy commandSpy(&helper, &WebGLTestHelper::command);
    QSignalSpy querySpy(&helper, &WebGLTestHelper::queryCommand);
    const int commandsBefore = commandSpy.count();
    const int queriesBefore = querySpy.count();

    // Synchronous: no live traffic between the counts and the checks.
    helper.parseBinaryMessage(message);

    QCOMPARE(commandSpy.count(), commandsBefore + 2);
    QCOMPARE(querySpy.count(), queriesBefore + 1);
    QCOMPARE(commandSpy.at(commandsBefore)[0].toString(), QLatin1String("finish"));
    QCOMPARE(commandSpy.at(commandsBefore + 1)[0].toString(), QLatin1String("viewport"));
    const auto viewportParameters = commandSpy.at(commandsBefore + 1)[1].toList();
    QCOMPARE(viewportParameters.size(), 4);
    QCOMPARE(viewportParameters.at(0).toInt(), 1);
    QCOMPARE(viewportParameters.at(3).toInt(), 4);
    QCOMPARE(querySpy.at(queriesBefore)[0].toString(), QLatin1String("getError"));
    QCOMPARE(querySpy.at(queriesBefore)[1].toInt(), 424242);
    QVERIFY(helper.maxRecordsPerMessage >= 3);
}

void test_webgl::checkCommandBatching_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

// A frame's GL commands arrive batched into one message.
void test_webgl::checkCommandBatching()
{
    QTRY_VERIFY_WITH_TIMEOUT(helper.maxRecordsPerMessage >= 2, 10000);
}

void test_webgl::checkServerAllocatedObjectIds_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

// glGen*/glCreate* arrive as commands carrying server-allocated ids,
// never as queries (that would desynchronize the record stream).
void test_webgl::checkServerAllocatedObjectIds()
{
    // Launcher delegates load images, forcing texture creation.
    QTRY_VERIFY_WITH_TIMEOUT(helper.hasTextures(), 10000);
    QVERIFY(!QTest::currentTestFailed());

    for (const auto &name : { QLatin1String("createProgram"),
                              QLatin1String("createShader"),
                              QLatin1String("genBuffers"),
                              QLatin1String("genFramebuffers"),
                              QLatin1String("genRenderbuffers"),
                              QLatin1String("genTextures") }) {
        QVERIFY2(!helper.queryHistory.contains(name),
                 qPrintable(name + QLatin1String(" arrived as a query, but its id is allocated server-side now")));
    }
    QVERIFY2(helper.commandHistory.contains(QLatin1String("genTextures")),
             "genTextures never arrived as a command carrying the allocated ids");
}

void test_webgl::checkStaleResponseIgnored_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
}

// A gl_response for an unknown id is ignored; rendering continues.
void test_webgl::checkStaleResponseIgnored()
{
    QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
    QTRY_VERIFY(helper.findSwapBuffers(spy));
    QVERIFY(!QTest::currentTestFailed());
    const int firstSwapId = helper.lastSwapBuffersId;

    const QJsonDocument bogusAnswer {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("gl_response") },
            { QLatin1String("id"), 999999 },
            { QLatin1String("value"), 0 }
        }
    };
    helper.sendTextMessage(bogusAnswer.toJson());

    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void test_webgl::checkMissingResponseSurvived_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
}

// Missing swapBuffers response: server times out after 1000 ms; a late
// answer for that id is ignored as stale.
void test_webgl::checkMissingResponseSurvived()
{
    QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
    QTRY_VERIFY(helper.findSwapBuffers(spy));
    QVERIFY(!QTest::currentTestFailed());
    const int firstSwapId = helper.lastSwapBuffersId;

    helper.skipNextSwapBuffers = true;
    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
    const int skippedSwapId = helper.lastSwapBuffersId;

    // Let the 1000 ms wait expire, then answer too late.
    QTest::qWait(1300);
    const QJsonDocument lateAnswer {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("gl_response") },
            { QLatin1String("id"), skippedSwapId },
            { QLatin1String("value"), 0 }
        }
    };
    helper.sendTextMessage(lateAnswer.toJson());

    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != skippedSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void test_webgl::checkNoCacheHeaders_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

// Served files change with the plugin; no-store prevents stale clients.
void test_webgl::checkNoCacheHeaders()
{
    for (const auto &path : { QStringLiteral("/"), QStringLiteral("/webqt.js") }) {
        auto reply = manager.get(QNetworkRequest(QUrl(QString("http://localhost:" QT_STRINGIFY(PORT)) + path)));
        QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
        QTRY_VERIFY(!replyFinishedSpy.isEmpty());
        QVERIFY(reply->error() == QNetworkReply::NoError);
        QCOMPARE(reply->rawHeader("Cache-Control"), QByteArrayLiteral("no-store"));
        reply->deleteLater();
    }
}

