#ifndef TEST_MOUSE_H
#define TEST_MOUSE_H

#include <QJsonObject>
#include <QTest>

#include <QtGui/qpa/qplatformwindow.h>

#include "recordingwindow.h"

class QWebSocket;

// QWebGLIntegrationPrivate::onTextMessageReceived: JSON "mouse" messages
// from the browser client must reach the QWindow as QMouseEvent(s).
// Deliberately dispatched through onTextMessageReceived() (not through
// handleMouse() directly): the "mouse" branch of the message dispatch is
// what is under test, and calling handleMouse() would pass even if that
// branch were removed. Runs in-process as the webgl platform app (like
// test_wheel), with a dummy QWebSocket and a fabricated ClientData
// registered in the integration's client list, instead of going through
// a websocket: the JSON -> mouse-event mapping and the dispatch are what
// are under test, not the transport.
class test_mouse : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void mouseMoveDeliversMouseMoveEvent();
    void mousePressDeliversMouseButtonPress();
    void mouseRightButtonPressDeliversRightButtonPress();
    void mouseClickDeliversPressThenRelease();
    void mouseMoveWithButtonHeldDeliversMouseMove();

private:
    QJsonObject mouseObject(Qt::MouseButtons buttons, double layerX, double layerY,
                            double clientX, double clientY, const QString &time) const;
    void dispatchMouse(const QJsonObject &object);
    // Dispatches a NoButton move, drains whatever Qt synthesizes and
    // clears the records, leaving Qt's (global) button state at
    // NoButton. Best-effort: in the broken state nothing is recorded
    // and the main dispatch below is what fails the test.
    void normalizeMouseButtonState();
    // Waits until at least `count` events have arrived, drains any
    // further events from the same dispatch, then fails with a dump
    // if the total is not exactly `count`.
    void waitForMouseEvents(int count);

    RecordingWindow *window = nullptr;
    QPlatformWindow *platformWindow = nullptr;
    QWebSocket *socket = nullptr;
    int winId = -1;
};

#endif // TEST_MOUSE_H
