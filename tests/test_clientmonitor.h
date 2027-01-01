#ifndef TEST_CLIENTMONITOR_H
#define TEST_CLIENTMONITOR_H

#include <QNetworkAccessManager>
#include <QTest>
#include <QWebSocket>

// Client monitor via the native interface. Runs in-process as the platform
// app itself (webgl platform selected before QGuiApplication) and emulates
// a browser client, so the monitor can be observed directly.
class test_clientmonitor : public QObject
{
    Q_OBJECT
private slots:
    void initialIsEmpty();
    void checkClientIpAddresses();

private:
    QNetworkAccessManager m_networkAccessManager;
    QWebSocket m_webSocket;
};

#endif // TEST_CLIENTMONITOR_H