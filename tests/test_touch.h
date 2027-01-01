#ifndef TEST_TOUCH_H
#define TEST_TOUCH_H

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include <QtGui/qpa/qplatformwindow.h>

#include "recordingwindow.h"

// QWebGLIntegrationPrivate::handleTouch: JSON "touch" messages from the
// browser client must reach the QWindow as QTouchEvent(s). Runs in-process
// as the webgl platform app (like test_clientmonitor), calling handleTouch()
// directly on a fabricated ClientData instead of going through a websocket:
// the JSON -> TouchPoint mapping is what is under test, not the transport.
class test_touch : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void touchStartDeliversPressedPoint();
    void touchEndDeliversReleasedPoint();
    void touchMoveDeliversMovedPoint();
    void touchMoveIncludesStationaryTouches();
    void touchMoveWithChangedAndStationaryTouches();
    void touchCancelDeliversTouchCancel();
    void touchStartMapsJsonFieldsToTouchPoint();

private:
    QJsonObject touchObject(const QString &eventType,
                            const QJsonArray &changedTouches,
                            const QJsonArray &stationaryTouches) const;
    void dispatchTouch(const QJsonObject &object);
    void waitForOneTouchEvent();
    // Presses the given touches via QWindowSystemInterface directly,
    // bypassing handleTouch(), so a sequence test can establish Qt's
    // active-touch state without depending on the changedTouches loop
    // under test. Records the first pressed point's id in lastPressedId
    // (-1 on failure) and clears the records for the next dispatch.
    void pressDirectly(const QJsonArray &changedTouches);

    RecordingWindow *window = nullptr;
    QPlatformWindow *platformWindow = nullptr;
    int winId = -1;
    int lastPressedId = -1;
};

#endif // TEST_TOUCH_H
