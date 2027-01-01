#include "test_touch.h"

#include "qwebglintegration_p.h"
#include "qwebglwindow.h"
#include <QtGui/qpa/qwindowsysteminterface.h>

#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>

#define PORT 29838

namespace {

// Fields touchToPoint() reads (see QWebGLIntegrationPrivate::handleTouch).
// Distinct values per field so a swapped mapping shows up in the assertions.
QJsonObject makeTouch(int identifier, double clientX, double clientY, double force = 0.75)
{
    return QJsonObject {
        { QStringLiteral("identifier"), identifier },
        { QStringLiteral("clientX"), clientX },
        { QStringLiteral("clientY"), clientY },
        { QStringLiteral("pageX"), clientX + 10 },
        { QStringLiteral("pageY"), clientY + 10 },
        { QStringLiteral("radiusX"), 10 },
        { QStringLiteral("radiusY"), 20 },
        { QStringLiteral("force"), force },
        { QStringLiteral("normalPositionX"), 0.25 },
        { QStringLiteral("normalPositionY"), 0.5 },
    };
}

QJsonArray oneTouch(int identifier, double clientX, double clientY, double force = 0.75)
{
    return QJsonArray { makeTouch(identifier, clientX, clientY, force) };
}

} // namespace

void test_touch::init()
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
    window->clearRecords();
    QVERIFY(QWebGLIntegrationPrivate::instance());
    QVERIFY(QWebGLIntegrationPrivate::instance()->touchDevice);
}

void test_touch::cleanup()
{
    delete platformWindow;
    platformWindow = nullptr;
    delete window;
    window = nullptr;
}

QJsonObject test_touch::touchObject(const QString &eventType,
                                    const QJsonArray &changedTouches,
                                    const QJsonArray &stationaryTouches) const
{
    return QJsonObject {
        { QStringLiteral("type"), QStringLiteral("touch") },
        { QStringLiteral("name"), winId },
        // handleTouch() uses QString::toULong() on "time".
        { QStringLiteral("time"), QStringLiteral("1000") },
        { QStringLiteral("event"), eventType },
        { QStringLiteral("changedTouches"), changedTouches },
        { QStringLiteral("stationaryTouches"), stationaryTouches },
    };
}

void test_touch::dispatchTouch(const QJsonObject &object)
{
    QWebGLIntegrationPrivate::ClientData clientData;
    clientData.platformWindows.append(static_cast<QWebGLWindow *>(platformWindow));
    QWebGLIntegrationPrivate::instance()->handleTouch(clientData, object);
}

void test_touch::waitForOneTouchEvent()
{
    // handleTouchEvent() posts the QTouchEvent; spin the event loop until
    // it arrives (or the timeout fails the test, e.g. when no event is
    // dispatched at all). QTRY_* failures do not abort, so callers must
    // bail out on an unexpected record count instead of indexing an
    // empty record list.
    QTRY_VERIFY_WITH_TIMEOUT(window->records.size() == 1, 2000);
}

// Qt only delivers Moved/Released/Stationary points for touches that were
// first delivered as Pressed (QGuiApplicationPrivate::processTouchEvent),
// and TouchCancel only to windows with active touches, so every sequence
// test first establishes an active press here, bypassing handleTouch().
// Qt remaps the JSON identifier via acquireCombinedPointId(), so the raw
// identifier must not be asserted; the assigned id is stored in
// lastPressedId.
void test_touch::pressDirectly(const QJsonArray &changedTouches)
{
    lastPressedId = -1;
    QList<QWindowSystemInterface::TouchPoint> points;
    for (const QJsonValue &value : changedTouches) {
        const auto touch = value.toObject();
        QWindowSystemInterface::TouchPoint point;
        point.id = touch.value(QStringLiteral("identifier")).toInt(0);
        point.pressure = touch.value(QStringLiteral("force")).toDouble(1.);
        const auto pageX = touch.value(QStringLiteral("pageX")).toDouble();
        const auto pageY = touch.value(QStringLiteral("pageY")).toDouble();
        const auto radiusX = touch.value(QStringLiteral("radiusX")).toDouble();
        const auto radiusY = touch.value(QStringLiteral("radiusY")).toDouble();
        point.area.setX(pageX - radiusX);
        point.area.setY(pageY - radiusY);
        point.area.setWidth(radiusX * 2);
        point.area.setHeight(radiusY * 2);
        point.normalPosition.setX(touch.value(QStringLiteral("normalPositionX")).toDouble());
        point.normalPosition.setY(touch.value(QStringLiteral("normalPositionY")).toDouble());
        point.rawPositions = {{ touch.value(QStringLiteral("clientX")).toDouble(),
                                touch.value(QStringLiteral("clientY")).toDouble() }};
        point.state = Qt::TouchPointPressed;
        points.append(point);
    }
    QWindowSystemInterface::handleTouchEvent(window, 1000,
                                             QWebGLIntegrationPrivate::instance()->touchDevice,
                                             points, Qt::NoModifier);
    waitForOneTouchEvent();
    if (window->records.size() != 1 || window->records.first().touchPoints.isEmpty())
        return;
    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchBegin);
    for (const auto &point : record.touchPoints)
        QCOMPARE(point.state, Qt::TouchPointPressed);
    lastPressedId = record.touchPoints.first().id;
    window->clearRecords();
}

void test_touch::touchStartDeliversPressedPoint()
{
    dispatchTouch(touchObject(QStringLiteral("touchstart"), oneTouch(7, 120, 80), {}));
    waitForOneTouchEvent();
    if (window->records.size() != 1 || window->records.first().touchPoints.isEmpty())
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchBegin);
    QCOMPARE(record.deviceName, QStringLiteral("EmulatedTouchDevice"));
    QCOMPARE(record.touchPoints.size(), 1);
    QVERIFY(record.touchPoints.first().id != -1);
    QCOMPARE(record.touchPoints.first().state, Qt::TouchPointPressed);
}

void test_touch::touchEndDeliversReleasedPoint()
{
    pressDirectly(oneTouch(7, 120, 80));
    QVERIFY(lastPressedId != -1);
    const int pressedId = lastPressedId;

    dispatchTouch(touchObject(QStringLiteral("touchend"), oneTouch(7, 120, 80), {}));
    waitForOneTouchEvent();
    if (window->records.size() != 1)
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchEnd);
    QCOMPARE(record.touchPoints.size(), 1);
    QCOMPARE(record.touchPoints.first().id, pressedId);
    QCOMPARE(record.touchPoints.first().state, Qt::TouchPointReleased);
}

void test_touch::touchMoveDeliversMovedPoint()
{
    pressDirectly(oneTouch(7, 120, 80));
    QVERIFY(lastPressedId != -1);
    const int pressedId = lastPressedId;

    dispatchTouch(touchObject(QStringLiteral("touchmove"), oneTouch(7, 130, 90), {}));
    waitForOneTouchEvent();
    if (window->records.size() != 1)
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchUpdate);
    QCOMPARE(record.touchPoints.size(), 1);
    QCOMPARE(record.touchPoints.first().id, pressedId);
    QCOMPARE(record.touchPoints.first().state, Qt::TouchPointMoved);
}

void test_touch::touchMoveIncludesStationaryTouches()
{
    // No changed touches: only the stationaryTouches loop can produce a
    // point here, so disabling that loop alone turns this test red.
    // The pressure change is required: Qt drops a stationary-only event
    // whose properties did not change.
    pressDirectly(oneTouch(3, 60, 40, /*force=*/0.75));
    QVERIFY(lastPressedId != -1);
    const int pressedId = lastPressedId;

    dispatchTouch(touchObject(QStringLiteral("touchmove"), {},
                              oneTouch(3, 60, 40, /*force=*/0.5)));
    waitForOneTouchEvent();
    if (window->records.size() != 1)
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchUpdate);
    QCOMPARE(record.touchPoints.size(), 1);
    QCOMPARE(record.touchPoints.first().id, pressedId);
    QCOMPARE(record.touchPoints.first().state, Qt::TouchPointStationary);
    QCOMPARE(record.touchPoints.first().pressure, qreal(0.5));
}

void test_touch::touchMoveWithChangedAndStationaryTouches()
{
    const QJsonArray pressed = QJsonArray { makeTouch(7, 120, 80), makeTouch(3, 60, 40) };
    pressDirectly(pressed);
    QVERIFY(lastPressedId != -1);
    const int firstPressedId = lastPressedId;
    // The moved point keeps the first pressed id; the stationary point
    // (identifier 3) must carry a different Qt id.

    dispatchTouch(touchObject(QStringLiteral("touchmove"), oneTouch(7, 130, 90),
                              oneTouch(3, 60, 40, /*force=*/0.5)));
    waitForOneTouchEvent();
    if (window->records.size() != 1)
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchUpdate);
    QCOMPARE(record.touchPoints.size(), 2);
    // changedTouches are appended before stationaryTouches.
    QCOMPARE(record.touchPoints.at(0).id, firstPressedId);
    QCOMPARE(record.touchPoints.at(0).state, Qt::TouchPointMoved);
    QCOMPARE(record.touchPoints.at(1).state, Qt::TouchPointStationary);
    QVERIFY(record.touchPoints.at(1).id != firstPressedId);
}

void test_touch::touchCancelDeliversTouchCancel()
{
    // Qt sends TouchCancel only to windows with active touches, so a
    // press must precede the cancel.
    pressDirectly(oneTouch(7, 120, 80));
    QVERIFY(lastPressedId != -1);

    dispatchTouch(touchObject(QStringLiteral("touchcancel"), oneTouch(7, 120, 80), {}));
    waitForOneTouchEvent();
    if (window->records.size() != 1)
        return;

    const auto record = window->records.first();
    QCOMPARE(record.type, QEvent::TouchCancel);
    QCOMPARE(record.deviceName, QStringLiteral("EmulatedTouchDevice"));
}

void test_touch::touchStartMapsJsonFieldsToTouchPoint()
{
    dispatchTouch(touchObject(QStringLiteral("touchstart"), oneTouch(7, 120, 80), {}));
    waitForOneTouchEvent();
    if (window->records.size() != 1 || window->records.first().touchPoints.isEmpty())
        return;

    const auto point = window->records.first().touchPoints.first();
    QVERIFY(point.id != -1);
    QCOMPARE(point.state, Qt::TouchPointPressed);
    QCOMPARE(point.pressure, qreal(0.75)); // "force"
    QCOMPARE(point.normalizedPos, QPointF(0.25, 0.5)); // normalPositionX/Y
    // screenPos is the centre of the area, i.e. (pageX, pageY).
    QCOMPARE(point.screenPos, QPointF(130, 90));
    // area is centred on (pageX, pageY) with diameters 2 * radiusX/Y.
    QCOMPARE(point.ellipseDiameters, QSizeF(20, 40));
    // rawPositions is the single (clientX, clientY) position.
    QCOMPARE(point.rawScreenPositions, QVector<QPointF> { QPointF(120, 80) });
}

int main(int argc, char *argv[])
{
    // In-process as the platform app: env must be set before QGuiApplication.
    // Port differs from test_webgl (29836) and test_clientmonitor (29837)
    // so the tests can run in parallel.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("webgl:port=" QT_STRINGIFY(PORT)));
#ifdef WEBGL_PLUGINS_DIR
    if (qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif
    QGuiApplication app(argc, argv);
    test_touch tc;
    return QTest::qExec(&tc, argc, argv);
}
