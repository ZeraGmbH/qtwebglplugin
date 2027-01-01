#include "test_wheel.h"

#include "qwebglintegration_p.h"
#include "qwebglwindow.h"

#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QWebSocket>

#include <algorithm>

#define PORT 29839

void test_wheel::init()
{
    window = new RecordingWindow;
    // Desktop windows take the early return in QWebGLWindow::create():
    // a real winId is assigned without a GL context, geometry or expose.
    window->setFlag(Qt::Desktop);
    auto *webglWindow = new QWebGLWindow(window);
    platformWindow = webglWindow;
    webglWindow->create();
    winId = platformWindow->winId();
    QVERIFY2(winId != -1, "QWebGLWindow::create() did not assign a winId");
    QVERIFY(QWebGLIntegrationPrivate::instance());

    // Register a fabricated client so onTextMessageReceived() finds a
    // ClientData (with this platform window) for the socket. No websocket
    // connection and no clientConnected(): findClientData() only matches
    // on the socket pointer.
    socket = new QWebSocket;
    auto *integrationPrivate = QWebGLIntegrationPrivate::instance();
    integrationPrivate->clients.mutex.lock();
    QWebGLIntegrationPrivate::ClientData clientData;
    clientData.socket = socket;
    clientData.platformWindows.append(static_cast<QWebGLWindow *>(platformWindow));
    integrationPrivate->clients.list.append(clientData);
    integrationPrivate->clients.mutex.unlock();

    window->clearRecords();
}

void test_wheel::cleanup()
{
    // Unregister first: QWebGLWindow::destroy() (via delete below) looks
    // the socket's client up again, and no client should remain.
    if (socket && QWebGLIntegrationPrivate::instance()) {
        auto *integrationPrivate = QWebGLIntegrationPrivate::instance();
        integrationPrivate->clients.mutex.lock();
        auto it = std::find_if(integrationPrivate->clients.list.begin(),
                               integrationPrivate->clients.list.end(),
                               [this](const QWebGLIntegrationPrivate::ClientData &data) {
                                   return data.socket == socket;
                               });
        if (it != integrationPrivate->clients.list.end())
            integrationPrivate->clients.list.erase(it);
        integrationPrivate->clients.mutex.unlock();
    }
    delete socket;
    socket = nullptr;
    delete platformWindow;
    platformWindow = nullptr;
    delete window;
    window = nullptr;
}

QJsonObject test_wheel::wheelObject(int deltaX, int deltaY) const
{
    // Field names and the numeric "time" match webqt.jsx's
    // handleMouseWheel(); handleWheel() reads "time" with toDouble().
    return QJsonObject {
        { QStringLiteral("type"), QStringLiteral("wheel") },
        { QStringLiteral("name"), winId },
        { QStringLiteral("layerX"), 120 },
        { QStringLiteral("layerY"), 80 },
        { QStringLiteral("clientX"), 200 },
        { QStringLiteral("clientY"), 160 },
        { QStringLiteral("deltaX"), deltaX },
        { QStringLiteral("deltaY"), deltaY },
        { QStringLiteral("deltaZ"), 0 },
        { QStringLiteral("time"), 1000 },
    };
}

void test_wheel::dispatchWheel(const QJsonObject &object)
{
    QWebGLIntegrationPrivate::instance()->onTextMessageReceived(
                socket, QString::fromUtf8(QJsonDocument(object).toJson()));
}

void test_wheel::waitForOneWheelEvent()
{
    // handleWheelEvent() posts the QWheelEvent; spin the event loop until
    // it arrives (or the timeout fails the test, e.g. when no event is
    // dispatched at all). QTRY_* failures do not abort, so callers must
    // bail out on an unexpected record count instead of indexing an
    // empty record list.
    QTRY_VERIFY_WITH_TIMEOUT(window->wheelRecords.size() == 1, 2000);
}

void test_wheel::wheelMessageDeliversVerticalWheelEvent()
{
    dispatchWheel(wheelObject(/*deltaX=*/0, /*deltaY=*/120));
    waitForOneWheelEvent();
    if (window->wheelRecords.size() != 1)
        return;

    const auto record = window->wheelRecords.first();
    // layerX/layerY -> local position, clientX/clientY -> global position.
    QCOMPARE(record.position, QPointF(120, 80));
    QCOMPARE(record.globalPosition, QPointF(200, 160));
    // handleWheel() passes an empty pixelDelta and negates deltaY into
    // the angleDelta's y component.
    QCOMPARE(record.pixelDelta, QPoint());
    QCOMPARE(record.angleDelta, QPoint(0, -120));
}

void test_wheel::wheelMessageDeliversHorizontalWheelEvent()
{
    dispatchWheel(wheelObject(/*deltaX=*/60, /*deltaY=*/0));
    waitForOneWheelEvent();
    if (window->wheelRecords.size() != 1)
        return;

    const auto record = window->wheelRecords.first();
    QCOMPARE(record.position, QPointF(120, 80));
    QCOMPARE(record.globalPosition, QPointF(200, 160));
    // deltaY == 0 selects the horizontal axis: negated deltaX in the
    // angleDelta's x component, y component zero.
    QCOMPARE(record.pixelDelta, QPoint());
    QCOMPARE(record.angleDelta, QPoint(-60, 0));
}

void test_wheel::wheelMessageWithBothDeltasUsesVerticalAxis()
{
    // handleWheel() picks the axis from deltaY != 0 alone and drops the
    // other component; pin that behaviour so a change to it is visible.
    dispatchWheel(wheelObject(/*deltaX=*/60, /*deltaY=*/120));
    waitForOneWheelEvent();
    if (window->wheelRecords.size() != 1)
        return;

    const auto record = window->wheelRecords.first();
    QCOMPARE(record.pixelDelta, QPoint());
    QCOMPARE(record.angleDelta, QPoint(0, -120));
}

int main(int argc, char *argv[])
{
    // In-process as the platform app: env must be set before QGuiApplication.
    // Port differs from test_webgl (29836), test_clientmonitor (29837) and
    // test_touch (29838) so the tests can run in parallel.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef WEBGL_PLUGINS_DIR
    if (qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    QGuiApplication app(argc, argv);
    test_wheel tc;
    return QTest::qExec(&tc, argc, argv);
}
