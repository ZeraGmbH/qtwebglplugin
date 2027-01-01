#ifndef TEST_WHEEL_H
#define TEST_WHEEL_H

#include <QJsonObject>
#include <QTest>

#include <QtGui/qpa/qplatformwindow.h>

#include "recordingwindow.h"

class QWebSocket;

// QWebGLIntegrationPrivate::onTextMessageReceived: JSON "wheel" messages
// from the browser client must reach the QWindow as QWheelEvent(s).
// Deliberately dispatched through onTextMessageReceived() (not through
// handleWheel() directly): the "wheel" branch of the message dispatch is
// what is under test, and calling handleWheel() would pass even if that
// branch were removed. Runs in-process as the webgl platform app (like
// test_touch), with a dummy QWebSocket and a fabricated ClientData
// registered in the integration's client list, instead of going through
// a websocket: the JSON -> wheel-event mapping and the dispatch are what
// are under test, not the transport.
class test_wheel : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void wheelMessageDeliversVerticalWheelEvent();
    void wheelMessageDeliversHorizontalWheelEvent();
    void wheelMessageWithBothDeltasUsesVerticalAxis();

private:
    QJsonObject wheelObject(int deltaX, int deltaY) const;
    void dispatchWheel(const QJsonObject &object);
    void waitForOneWheelEvent();

    RecordingWindow *window = nullptr;
    QPlatformWindow *platformWindow = nullptr;
    QWebSocket *socket = nullptr;
    int winId = -1;
};

#endif // TEST_WHEEL_H
