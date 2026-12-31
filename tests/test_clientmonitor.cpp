#include "test_clientmonitor.h"
#include "qwebglclientmonitor.h"
#include <QtGui/qpa/qplatformnativeinterface.h>
#include <cstdio>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QNetworkReply>
#include <QSignalSpy>

#define PORT 29837

void test_clientmonitor::initialIsEmpty()
{
    QPlatformNativeInterface *nativeInterface = QGuiApplication::platformNativeInterface();
    // Printed before the QVERIFYs below so a failure here shows which
    // lookup returned null (diagnostics only; see main()).
    QWebGLClientMonitor *monitor = nativeInterface
            ? static_cast<QWebGLClientMonitor *>(nativeInterface->nativeResourceForIntegration("webglClientMonitor"))
            : nullptr;
    fprintf(stderr, "test_clientmonitor: initialIsEmpty: platformName=%s nativeInterface=%p monitor=%p\n",
            qPrintable(QGuiApplication::platformName()), static_cast<void *>(nativeInterface),
            static_cast<void *>(monitor));
    QVERIFY(nativeInterface);
    QVERIFY(monitor);
    QVERIFY(monitor->clientIpAddresses().isEmpty());
}

void test_clientmonitor::checkClientIpAddresses()
{
    QPlatformNativeInterface *nativeInterface = QGuiApplication::platformNativeInterface();
    QWebGLClientMonitor *monitor = static_cast<QWebGLClientMonitor *>(nativeInterface->nativeResourceForIntegration("webglClientMonitor"));
    QSignalSpy spy(monitor, &QWebGLClientMonitor::sigClientConnectedChanged);

    // Connect the way a browser does: the served webqt.js says which
    // websocket port to use, and a "connect" message registers the client.
    // Connect to 127.0.0.1 explicitly, not "localhost": what localhost
    // resolves to is environment-dependent (in the GitHub Actions
    // container it is not a loopback address), and the server records
    // the peer address, so the loopback assertion below only holds if
    // the client really connects over loopback. The server listens on
    // QHostAddress::Any, so 127.0.0.1 reaches it in every environment.
    QNetworkReply *reply = m_networkAccessManager.get(QNetworkRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/webqt.js").arg(PORT))));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    // QTRY_VERIFY, not QSignalSpy::wait(): wait() compares against the
    // count at entry and returns false immediately if the signal was
    // recorded before wait() was called, instead of blocking for the
    // timeout. Polling with QTRY_VERIFY avoids that race (same pattern
    // as test_webgl::checkNoCacheHeaders).
    QTRY_VERIFY(!replyFinishedSpy.isEmpty());
    QVERIFY(reply->error() == QNetworkReply::NoError);

    reply->readLine();
    const auto portLine = reply->readLine();
    reply->deleteLater();
    const auto websocketPort =
            QRegularExpression(QStringLiteral("var port = (\\d+);")).match(portLine).captured(1);
    QVERIFY2(!websocketPort.isEmpty(), qPrintable(QStringLiteral("Cannot parse the websocket port from: %1").arg(QString::fromUtf8(portLine))));

    QSignalSpy connected(&m_webSocket, &QWebSocket::connected);
    m_webSocket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(websocketPort)));
    QTRY_VERIFY(!connected.isEmpty());
    const QJsonDocument connectMessage {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("connect") },
            { QLatin1String("width"), 1920 },
            { QLatin1String("height"), 1080 },
            { QLatin1String("physicalWidth"), 531.3 },
            { QLatin1String("physicalHeight"), 298.9 }
        }
    };
    m_webSocket.sendTextMessage(connectMessage.toJson());

    QTRY_COMPARE(spy.count(), 1);
    const auto ipAddresses = monitor->clientIpAddresses();
    QCOMPARE(ipAddresses.size(), 1);
    // The test connects to 127.0.0.1 explicitly (see above), so the
    // recorded peer address must be loopback. Compare with
    // QHostAddress::isLoopback(), not string equality: the dual-stack
    // "Any" listener reports an IPv4 connection as "::ffff:127.0.0.1".
    fprintf(stderr, "test_clientmonitor: clientIpAddresses=%s\n",
            qPrintable(ipAddresses.join(QLatin1String(", "))));
    QVERIFY(QHostAddress(ipAddresses.first()).isLoopback());

    // Disconnecting removes the address again and emits the signal once more.
    m_webSocket.close();
    QTRY_COMPARE(spy.count(), 2);
    QCOMPARE(monitor->clientIpAddresses().size(), 0);
}

int main(int argc, char *argv[])
{
    // Run in-process as the webgl platform application: the platform plugin
    // and its servers start with the QGuiApplication constructor, so the
    // environment must be set up before that. The port differs from
    // test_webgl's, so both tests can run at the same time.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef WEBGL_PLUGINS_DIR
    if (qgetenv("QT_PLUGIN_PATH").isEmpty()) {
        // WEBGL_PLUGINS_DIR is the build tree's plugins directory, set by
        // CMake to the same location the qwebgl target outputs to (mirrors
        // webgl-testlib's fallback).
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    // Diagnostics: if the platform plugin is not loaded (e.g. a
    // QT_QPA_PLATFORM inherited from the test runner winning over the
    // qputenv above, or QT_PLUGIN_PATH pointing elsewhere), the failing
    // test reports no useful reason, so record the effective settings.
    // Plain fprintf: QtTest's message handler does not forward qDebug /
    // qWarning output emitted before QTest::qExec, and these diagnostics
    // exist for plain ctest -V runs.
    fprintf(stderr, "test_clientmonitor: QT_QPA_PLATFORM=%s QT_PLUGIN_PATH=%s\n",
            qgetenv("QT_QPA_PLATFORM").constData(), qgetenv("QT_PLUGIN_PATH").constData());
#ifdef WEBGL_PLUGINS_DIR
    fprintf(stderr, "test_clientmonitor: WEBGL_PLUGINS_DIR=%s exists=%d\n",
            WEBGL_PLUGINS_DIR, QDir(QString::fromLatin1(WEBGL_PLUGINS_DIR)).exists());
#endif
    QGuiApplication app(argc, argv);
    fprintf(stderr, "test_clientmonitor: platformName=%s\n",
            qPrintable(QGuiApplication::platformName()));
    test_clientmonitor tc;
    return QTest::qExec(&tc, argc, argv);
}