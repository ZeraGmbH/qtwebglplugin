#include "test_httpserver.h"
#include "polldevice.h"
#include "qwebglhttpserver.h"
#include <QCoreApplication>
#include <QHostAddress>
#include <QIODevice>
#include <QSignalSpy>
#include <QTcpSocket>

void test_httpserver::customDevicePollingStopsOnDisconnect()
{
    QWebGLHttpServer server(nullptr); // custom-device path needs no websocket server
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QVERIFY(server.serverPort() != 0);

    PollDevice device;
    device.open(QIODevice::ReadOnly);
    device.produce("initial\n");
    server.setCustomRequestDevice(QStringLiteral("/poll"), &device);

    QTcpSocket client;
    QSignalSpy connected(&client, &QTcpSocket::connected);
    client.connectToHost(QHostAddress::LocalHost, server.serverPort());
    QVERIFY(connected.wait(5000));

    QSignalSpy readyRead(&client, &QTcpSocket::readyRead);
    client.write("GET /poll HTTP/1.1\r\nHost: localhost\r\n\r\n");
    QVERIFY(readyRead.wait(5000));
    QTest::qWait(100);
    QVERIFY(client.readAll().contains("initial\n"));

    // Pushed to the connected client by the 1-second poll timer.
    device.produce("polled\n");
    QVERIFY(readyRead.wait(3000));
    QTest::qWait(100);
    QVERIFY(client.readAll().contains("polled\n"));

    // Poll timer must die with the server-side socket (deleteLater()).
    client.disconnectFromHost();
    QTRY_VERIFY(client.state() == QTcpSocket::UnconnectedState);
    QTest::qWait(300); // let the server-side deleteLater() run

    device.produce("after-disconnect\n");
    QTest::qWait(1500); // more than one poll interval
    QCOMPARE(device.unread(), QByteArrayLiteral("after-disconnect\n"));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    test_httpserver tc;
    return QTest::qExec(&tc, argc, argv);
}
