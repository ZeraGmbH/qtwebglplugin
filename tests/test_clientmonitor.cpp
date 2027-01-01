#include "test_clientmonitor.h"
#include "qwebglclientmonitor.h"
#include <QtGui/qpa/qplatformnativeinterface.h>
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
    QVERIFY(nativeInterface);
    QWebGLClientMonitor *monitor = static_cast<QWebGLClientMonitor *>(nativeInterface->nativeResourceForIntegration("webglClientMonitor"));
    QVERIFY(monitor);
    QVERIFY(monitor->clientIpAddresses().isEmpty());
}

void test_clientmonitor::checkClientIpAddresses()
{
    QPlatformNativeInterface *nativeInterface = QGuiApplication::platformNativeInterface();
    QWebGLClientMonitor *monitor = static_cast<QWebGLClientMonitor *>(nativeInterface->nativeResourceForIntegration("webglClientMonitor"));
    QSignalSpy spy(monitor, &QWebGLClientMonitor::sigClientConnectedChanged);

    // Via webqt.js (websocket port) + a "connect" message.
    QNetworkReply *reply = m_networkAccessManager.get(QNetworkRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/webqt.js").arg(PORT))));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    QVERIFY(replyFinishedSpy.wait(5000));

    reply->readLine();
    const auto portLine = reply->readLine();
    reply->deleteLater();
    const auto websocketPort =
            QRegularExpression(QStringLiteral("var port = (\\d+);")).match(portLine).captured(1);
    QVERIFY2(!websocketPort.isEmpty(), qPrintable(QStringLiteral("Cannot parse the websocket port from: %1").arg(QString::fromUtf8(portLine))));

    QSignalSpy connected(&m_webSocket, &QWebSocket::connected);
    m_webSocket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(websocketPort)));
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
    m_webSocket.sendTextMessage(connectMessage.toJson());

    QTRY_COMPARE(spy.count(), 1);
    const auto ipAddresses = monitor->clientIpAddresses();
    QCOMPARE(ipAddresses.size(), 1);
    QVERIFY(QHostAddress(ipAddresses.first()).isLoopback());

    m_webSocket.close();
    QTRY_COMPARE(spy.count(), 2);
    QCOMPARE(monitor->clientIpAddresses().size(), 0);
}

int main(int argc, char *argv[])
{
    // In-process as the platform app: env must be set before QGuiApplication.
    // Port differs from test_webgl's so both can run in parallel.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef WEBGL_PLUGINS_DIR
    if (qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    QGuiApplication app(argc, argv);
    test_clientmonitor tc;
    return QTest::qExec(&tc, argc, argv);
}