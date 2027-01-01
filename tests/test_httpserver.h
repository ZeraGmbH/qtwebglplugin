#ifndef TEST_HTTPSERVER_H
#define TEST_HTTPSERVER_H

#include <QTest>

// QWebGLHttpServer custom-device polling: push new data to connected
// clients, stop (without touching the device) on disconnect. Standalone,
// no platform plugin.
class test_httpserver : public QObject
{
    Q_OBJECT
private slots:
    void customDevicePollingStopsOnDisconnect();
};

#endif // TEST_HTTPSERVER_H
