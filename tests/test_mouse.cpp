#include "test_mouse.h"

#include "qwebglintegration_p.h"
#include "qwebglwindow.h"

#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QWebSocket>

#include <algorithm>

#define PORT 29840

void test_mouse::init()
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

void test_mouse::cleanup()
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

QJsonObject test_mouse::mouseObject(Qt::MouseButtons buttons, double layerX, double layerY,
                                    double clientX, double clientY, const QString &time) const
{
    // Field names and the string "time" match webqt.jsx's
    // sendMouseEvent() (and WebGLTestHelper::sendMouseEvent());
    // handleMouse() reads "time" with toString().toULong(). "buttons"
    // is already a Qt::MouseButtons bitmask (webqt.jsx's mapButton():
    // left 1, right 2, middle 4).
    return QJsonObject {
        { QStringLiteral("type"), QStringLiteral("mouse") },
        { QStringLiteral("name"), winId },
        { QStringLiteral("buttons"), int(buttons) },
        { QStringLiteral("layerX"), layerX },
        { QStringLiteral("layerY"), layerY },
        { QStringLiteral("clientX"), clientX },
        { QStringLiteral("clientY"), clientY },
        { QStringLiteral("time"), time },
    };
}

void test_mouse::dispatchMouse(const QJsonObject &object)
{
    QWebGLIntegrationPrivate::instance()->onTextMessageReceived(
                socket, QString::fromUtf8(QJsonDocument(object).toJson()));
}

void test_mouse::normalizeMouseButtonState()
{
    // Distinct position from every test dispatch below: Qt suppresses
    // a MouseMove delivered at the position of the previous one.
    dispatchMouse(mouseObject(Qt::NoButton, 10, 10, 20, 20,
                              QStringLiteral("999")));
    for (int waited = 0; waited < 500 && window->mouseRecords.isEmpty(); waited += 10)
        QTest::qWait(10);
    // Drain a trailing press/release from the same dispatch, if any.
    QTest::qWait(100);
    window->clearRecords();
}

void test_mouse::waitForMouseEvents(int count)
{
    // handleMouseEvent() posts the QMouseEvent(s); spin the event loop
    // until they arrive (or the timeout fails the test, e.g. when the
    // "mouse" branch is disabled and no event is dispatched at all).
    // Manual polling instead of QTRY_*: QTRY returns from the caller
    // on timeout, which would hide what was actually recorded.
    // Wait for >= count, then drain: a single legacy (type=None)
    // dispatch can synthesize a move plus a press/release, and both
    // may land in the same event-loop turn, so polling for exactly
    // `count` is racy. Callers must bail out on an unexpected record
    // count instead of indexing an empty record list.
    for (int waited = 0; waited < 2000 && window->mouseRecords.size() < count; waited += 10)
        QTest::qWait(10);
    QTest::qWait(100);
    if (window->mouseRecords.size() != count) {
        QString dump;
        for (const auto &record : window->mouseRecords)
            dump += QStringLiteral(" [type=%1 local=(%2,%3) screen=(%4,%5) button=%6 buttons=%7 ts=%8]")
                            .arg(int(record.type)).arg(record.localPos.x()).arg(record.localPos.y())
                            .arg(record.screenPos.x()).arg(record.screenPos.y())
                            .arg(int(record.button)).arg(int(record.buttons)).arg(record.timestamp);
        QFAIL(qPrintable(QStringLiteral("expected %1 mouse event(s), got %2:%3")
                             .arg(count).arg(window->mouseRecords.size()).arg(dump)));
    }
}

// handleMouse() calls handleMouseEvent() with button=Qt::NoButton and
// type=QEvent::None, so Qt 5.15 synthesizes from the button-state
// change: a MouseMove carrying the *previous* button state, followed
// by a MouseButtonPress/Release for the changed button. The tests
// below pin that two-event sequence, not a single event.
void test_mouse::mouseMoveDeliversMouseMoveEvent()
{
    normalizeMouseButtonState();
    dispatchMouse(mouseObject(Qt::NoButton, 120.5, 80.25, 200.75, 160.5,
                              QStringLiteral("1000")));
    waitForMouseEvents(1);
    if (window->mouseRecords.size() != 1)
        return;

    const auto record = window->mouseRecords.first();
    // layerX/layerY -> local position, clientX/clientY -> global
    // (screen) position; no button state change, so a plain move.
    QCOMPARE(record.type, QEvent::MouseMove);
    QCOMPARE(record.localPos, QPointF(120.5, 80.25));
    QCOMPARE(record.screenPos, QPointF(200.75, 160.5));
    QCOMPARE(record.button, Qt::NoButton);
    QCOMPARE(record.buttons, Qt::NoButton);
    QCOMPARE(record.modifiers, Qt::NoModifier);
    QCOMPARE(record.timestamp, ulong(1000));
}

void test_mouse::mousePressDeliversMouseButtonPress()
{
    normalizeMouseButtonState();
    dispatchMouse(mouseObject(Qt::LeftButton, 120.5, 80.25, 200.75, 160.5,
                              QStringLiteral("1000")));
    waitForMouseEvents(2);
    if (window->mouseRecords.size() != 2)
        return;

    // The move first carries the previous (NoButton) state...
    const auto move = window->mouseRecords.at(0);
    QCOMPARE(move.type, QEvent::MouseMove);
    QCOMPARE(move.localPos, QPointF(120.5, 80.25));
    QCOMPARE(move.screenPos, QPointF(200.75, 160.5));
    QCOMPARE(move.button, Qt::NoButton);
    QCOMPARE(move.buttons, Qt::NoButton);
    QCOMPARE(move.timestamp, ulong(1000));

    // ...then the press for the newly held button.
    const auto press = window->mouseRecords.at(1);
    QCOMPARE(press.type, QEvent::MouseButtonPress);
    QCOMPARE(press.localPos, QPointF(120.5, 80.25));
    QCOMPARE(press.screenPos, QPointF(200.75, 160.5));
    QCOMPARE(press.button, Qt::LeftButton);
    QCOMPARE(press.buttons, Qt::LeftButton);
    QCOMPARE(press.modifiers, Qt::NoModifier);
    QCOMPARE(press.timestamp, ulong(1000));
}

void test_mouse::mouseRightButtonPressDeliversRightButtonPress()
{
    normalizeMouseButtonState();
    dispatchMouse(mouseObject(Qt::RightButton, 120.5, 80.25, 200.75, 160.5,
                              QStringLiteral("1000")));
    waitForMouseEvents(2);
    if (window->mouseRecords.size() != 2)
        return;

    QCOMPARE(window->mouseRecords.at(0).type, QEvent::MouseMove);
    QCOMPARE(window->mouseRecords.at(0).buttons, Qt::NoButton);

    const auto press = window->mouseRecords.at(1);
    QCOMPARE(press.type, QEvent::MouseButtonPress);
    QCOMPARE(press.button, Qt::RightButton);
    QCOMPARE(press.buttons, Qt::RightButton);
}

void test_mouse::mouseClickDeliversPressThenRelease()
{
    // Mirrors WebGLTestHelper::sendMouseClick(): LeftButton, then
    // NoButton. The release uses a distinct position: Qt suppresses
    // a MouseMove at the position of the previous one, so a
    // same-position release would only deliver the release itself.
    normalizeMouseButtonState();
    dispatchMouse(mouseObject(Qt::LeftButton, 120.5, 80.25, 200.75, 160.5,
                              QStringLiteral("1000")));
    waitForMouseEvents(2);
    if (window->mouseRecords.size() != 2)
        return;

    const auto press = window->mouseRecords.at(1);
    QCOMPARE(press.type, QEvent::MouseButtonPress);
    QCOMPARE(press.button, Qt::LeftButton);
    QCOMPARE(press.buttons, Qt::LeftButton);
    QCOMPARE(press.timestamp, ulong(1000));

    dispatchMouse(mouseObject(Qt::NoButton, 130.5, 90.25, 210.75, 170.5,
                              QStringLiteral("1001")));
    waitForMouseEvents(4);
    if (window->mouseRecords.size() != 4)
        return;

    // The move first carries the previous (LeftButton) state...
    const auto move = window->mouseRecords.at(2);
    QCOMPARE(move.type, QEvent::MouseMove);
    QCOMPARE(move.localPos, QPointF(130.5, 90.25));
    QCOMPARE(move.screenPos, QPointF(210.75, 170.5));
    QCOMPARE(move.button, Qt::NoButton);
    QCOMPARE(move.buttons, Qt::LeftButton);
    QCOMPARE(move.timestamp, ulong(1001));

    // ...then the release, with the button state cleared.
    const auto release = window->mouseRecords.at(3);
    QCOMPARE(release.type, QEvent::MouseButtonRelease);
    QCOMPARE(release.localPos, QPointF(130.5, 90.25));
    QCOMPARE(release.screenPos, QPointF(210.75, 170.5));
    QCOMPARE(release.button, Qt::LeftButton);
    QCOMPARE(release.buttons, Qt::NoButton);
    QCOMPARE(release.timestamp, ulong(1001));
}

void test_mouse::mouseMoveWithButtonHeldDeliversMouseMove()
{
    normalizeMouseButtonState();
    dispatchMouse(mouseObject(Qt::LeftButton, 120.5, 80.25, 200.75, 160.5,
                              QStringLiteral("1000")));
    waitForMouseEvents(2);
    if (window->mouseRecords.size() != 2)
        return;
    window->clearRecords();

    // Buttons unchanged (still LeftButton) but position changed: a
    // single move carrying the held button state, not another press.
    dispatchMouse(mouseObject(Qt::LeftButton, 130.5, 90.25, 210.75, 170.5,
                              QStringLiteral("1002")));
    waitForMouseEvents(1);
    if (window->mouseRecords.size() != 1)
        return;

    const auto record = window->mouseRecords.first();
    QCOMPARE(record.type, QEvent::MouseMove);
    QCOMPARE(record.localPos, QPointF(130.5, 90.25));
    QCOMPARE(record.screenPos, QPointF(210.75, 170.5));
    QCOMPARE(record.button, Qt::NoButton);
    QCOMPARE(record.buttons, Qt::LeftButton);
    QCOMPARE(record.timestamp, ulong(1002));
}

int main(int argc, char *argv[])
{
    // In-process as the platform app: env must be set before QGuiApplication.
    // Port differs from test_webgl (29836), test_clientmonitor (29837),
    // test_touch (29838) and test_wheel (29839) so the tests can run
    // in parallel.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef WEBGL_PLUGINS_DIR
    if (qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    QGuiApplication app(argc, argv);
    test_mouse tc;
    return QTest::qExec(&tc, argc, argv);
}
