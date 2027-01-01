#include "test_httpserver.h"
#include "qwebglhttpserver.h"
#include <QCoreApplication>
#include <QHostAddress>
#include <QIODevice>
#include <QSignalSpy>
#include <QTcpSocket>

#include <cstring>

// Stream-like device: produced data is available until drained.
// (QBuffer cannot model this: bytesAvailable() is size - position.)
class PollDevice : public QIODevice
{
    Q_OBJECT
public:
    void produce(const QByteArray &chunk)
    {
        m_data.append(chunk);
        Q_EMIT readyRead();
    }

    QByteArray unread() const { return m_data; }

    // Server polls this for new data.
    qint64 bytesAvailable() const override { return m_data.size(); }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const auto count = qMin<qint64>(maxSize, m_data.size());
        if (count > 0) {
            std::memcpy(data, m_data.constData(), count);
            m_data.remove(0, count);
        }
        return count;
    }
    qint64 writeData(const char *, qint64) override { return -1; }
    bool isSequential() const override { return true; }

private:
    QByteArray m_data;
};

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

#include "test_httpserver.moc"
