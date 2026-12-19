/****************************************************************************
**
** Copyright (C) 2026 The Qt Company Ltd.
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

#include "test_clientmonitor.h"

#include <QtCore/qdir.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qregularexpression.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpa/qplatformnativeinterface.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtTest/qsignalspy.h>

#define PORT 29837

// Documentation: the hosting application learns about connecting and
// disconnecting browser clients from the monitor the plugin offers as a
// native resource. The monitor's clientIpAddresses property lists the
// address of every connected client (one entry per connection), and
// sigClientConnectedChanged() is emitted whenever that set changes - on
// connect as well as on disconnect. The application reaches the monitor
// through the string-based interface, because the plugin is a loadable
// module the application does not link against.
void test_clientmonitor::checkClientIpAddresses()
{
    auto *nativeInterface = QGuiApplication::platformNativeInterface();
    QVERIFY(nativeInterface);
    auto *monitor = static_cast<QObject *>(
                nativeInterface->nativeResourceForIntegration("webglClientMonitor"));
    QVERIFY2(monitor, "The plugin does not offer a webglClientMonitor native resource");

    const auto *metaObject = monitor->metaObject();
    const int propertyIndex = metaObject->indexOfProperty("clientIpAddresses");
    QVERIFY2(propertyIndex != -1, "The monitor has no clientIpAddresses property");
    const QMetaProperty property = metaObject->property(propertyIndex);

    QVERIFY(property.read(monitor).toStringList().isEmpty());

    QSignalSpy spy(monitor, SIGNAL(sigClientConnectedChanged()));

    // Connect the way a browser does: the served webqt.js says which
    // websocket port to use, and a "connect" message registers the client.
    auto reply = manager.get(QNetworkRequest(QUrl(QStringLiteral("http://localhost:%1/webqt.js").arg(PORT))));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    QVERIFY(replyFinishedSpy.wait(5000));
    reply->readLine();
    const auto portLine = reply->readLine();
    reply->deleteLater();
    const auto websocketPort =
            QRegularExpression(QStringLiteral("var port = (\\d+);")).match(portLine).captured(1);
    QVERIFY2(!websocketPort.isEmpty(), qPrintable(QStringLiteral("Cannot parse the websocket port from: %1").arg(QString::fromUtf8(portLine))));

    QSignalSpy connected(&webSocket, &QWebSocket::connected);
    webSocket.open(QUrl(QStringLiteral("ws://localhost:%1").arg(websocketPort)));
    QVERIFY(connected.wait(5000));
    const QJsonDocument connectMessage {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("connect") },
            { QLatin1String("width"), 1920 },
            { QLatin1String("height"), 1080 },
            { QLatin1String("physicalWidth"), 531.3 },
            { QLatin1String("physicalHeight"), 298.9 }
        }
    };
    webSocket.sendTextMessage(connectMessage.toJson());

    QTRY_COMPARE(spy.count(), 1);
    const auto ipAddresses = property.read(monitor).toStringList();
    QCOMPARE(ipAddresses.size(), 1);
    // The test connects over the loopback interface.
    QVERIFY(ipAddresses.first() == QLatin1String("127.0.0.1")
            || ipAddresses.first() == QLatin1String("::1"));

    // Disconnecting removes the address again and emits the signal once more.
    webSocket.close();
    QTRY_COMPARE(spy.count(), 2);
    QVERIFY(property.read(monitor).toStringList().isEmpty());
}

int main(int argc, char *argv[])
{
    // Run in-process as the webgl platform application: the platform plugin
    // and its servers start with the QGuiApplication constructor, so the
    // environment must be set up before that. The port differs from
    // test_webgl's, so both tests can run at the same time.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef QT_TESTCASE_BUILDDIR
    if (qgetenv("QT_PLUGIN_PATH").isEmpty()) {
        // The plugin is built into <build>/plugins, four levels above this
        // test's build directory (mirrors webgl-testlib's fallback).
        const QString pluginsDir = QDir::cleanPath(
                    QString::fromLatin1(QT_TESTCASE_BUILDDIR)
                    + QLatin1String("/../../../../plugins"));
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    QGuiApplication app(argc, argv);
    test_clientmonitor tc;
    return QTest::qExec(&tc, argc, argv);
}