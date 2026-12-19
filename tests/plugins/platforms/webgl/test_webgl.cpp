/****************************************************************************
**
** Copyright (C) 2018 The Qt Company Ltd.
** Contact: https://www.qt.io/licensing/
**
** This file is part of the Qt WebGL module of the Qt Toolkit.
**
** $QT_BEGIN_LICENSE:GPL$
** Commercial License Usage
** Licensees holding valid commercial Qt licenses may use this file in
** accordance with the commercial license agreement provided with the
** Software or, alternatively, in accordance with the terms contained in
** a written agreement between you and The Qt Company. For licensing terms
** and conditions see https://www.qt.io/terms-conditions. For further
** information use the contact form at https://www.qt.io/contact-us.
**
** GNU General Public License Usage
** Alternatively, this file may be used under the terms of the GNU
** General Public License version 3 or (at your option) any later version
** approved by the KDE Free Qt Foundation. The licenses are as published by
** the Free Software Foundation and appearing in the file LICENSE.GPL3
** included in the packaging of this file. Please review the following
** information to ensure the GNU General Public License requirements will
** be met: https://www.gnu.org/licenses/gpl-3.0.html.
**
** $QT_END_LICENSE$
**
****************************************************************************/

#include "test_webgl.h"

#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtNetwork/qnetworkreply.h>

#define PORT 29836

void test_webgl::init()
{
    QFETCH(QString, scene);

    QVERIFY(helper.start(scene, PORT));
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

// Documentation: the parser must split a batched message into individual
// records exactly the way the server serializes them (see
// QWebGLWebSocketServer::serializeGlCommand): [quint32 recordSize][record],
// where a record is a function index, an optional response id, typed
// parameters and the 0xbaadf00d end-of-record magic.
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
        // A QDataStream constructed on a QByteArray that already has content
        // positions at the beginning and overwrites it, so the length prefix
        // goes into a fresh buffer first and the record is appended behind it
        // - the same way QWebGLWebSocketServer::queueGlCommand frames records.
        QByteArray framed;
        {
            QDataStream stream(&framed, QIODevice::WriteOnly);
            stream << quint32(record.size());
        }
        framed.append(record);
        message.append(framed);
    };

    // A non-blocking command without parameters, a non-blocking command with
    // parameters and a blocking command - all in one message.
    appendRecord(QLatin1String("finish"), false, 0, {});
    appendRecord(QLatin1String("viewport"), false, 0,
                 { QVariant(int(1)), QVariant(int(2)), QVariant(int(3)), QVariant(int(4)) });
    appendRecord(QLatin1String("getError"), true, 424242, {});

    QSignalSpy commandSpy(&helper, &WebGLTestHelper::command);
    QSignalSpy querySpy(&helper, &WebGLTestHelper::queryCommand);
    const int commandsBefore = commandSpy.count();
    const int queriesBefore = querySpy.count();

    // Called directly: the whole message is parsed synchronously, so no live
    // traffic can slip between the counts above and the comparisons below.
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

// Documentation: the server batches a frame's GL commands into a single
// websocket message (length-prefixed records) instead of sending one message
// per command; commands awaiting a response flush the buffer immediately.
void test_webgl::checkCommandBatching()
{
    QTRY_VERIFY_WITH_TIMEOUT(helper.maxRecordsPerMessage >= 2, 10000);
}

void test_webgl::checkServerAllocatedObjectIds_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

// Documentation: object ids are allocated server-side and travel with the
// creation commands. The glGen*/glCreate* functions must never arrive as
// queries anymore - parsing a response id for them would desynchronize the
// record stream.
void test_webgl::checkServerAllocatedObjectIds()
{
    // The launcher's list delegates load images, which forces texture
    // creation.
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

// Documentation: a gl_response for an id the server never asked about (e.g.
// because the client lost sync or the call already timed out) is ignored
// without killing the connection or the rendering.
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

    // The next click forces another frame; it must still arrive and be
    // answered normally.
    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void test_webgl::checkMissingResponseSurvived_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
}

// Documentation: the server survives a missing swapBuffers response - it
// waits 1000 ms, gives up and continues - and a late answer for the timed-out
// id is ignored as stale instead of desynchronizing the response handling.
void test_webgl::checkMissingResponseSurvived()
{
    QSignalSpy spy(&helper, &WebGLTestHelper::queryCommand);
    QTRY_VERIFY(helper.findSwapBuffers(spy));
    QVERIFY(!QTest::currentTestFailed());
    const int firstSwapId = helper.lastSwapBuffersId;

    // Drop the response to the next swapBuffers.
    helper.skipNextSwapBuffers = true;
    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
    const int skippedSwapId = helper.lastSwapBuffersId;

    // Let the server's 1000 ms wait expire, then answer too late: the id has
    // been cleaned up by then, so the answer must be ignored.
    QTest::qWait(1300);
    const QJsonDocument lateAnswer {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("gl_response") },
            { QLatin1String("id"), skippedSwapId },
            { QLatin1String("value"), 0 }
        }
    };
    helper.sendTextMessage(lateAnswer.toJson());

    // Resume normal operation: the next click's frame must still arrive and
    // be answered.
    helper.sendMouseClick(0, 0, helper.currentWinId());
    QTRY_VERIFY(helper.lastSwapBuffersId != skippedSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void test_webgl::checkNoCacheHeaders_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in test_webgl::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

// Documentation: the served files (index.html, webqt.js) are compiled into
// the plugin, so they change whenever the plugin is updated. Without
// no-store the browser may keep a stale copy of the old client, which then
// talks an outdated protocol to the new server.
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

QTEST_MAIN(test_webgl)
