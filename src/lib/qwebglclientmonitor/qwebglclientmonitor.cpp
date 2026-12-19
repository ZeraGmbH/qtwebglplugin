#include "qwebglclientmonitor.h"

QT_BEGIN_NAMESPACE

QWebGLClientMonitor::QWebGLClientMonitor(QObject *parent) :
    QObject(parent)
{
}

QStringList QWebGLClientMonitor::clientIpAddresses() const
{
    return ipAddresses;
}

void QWebGLClientMonitor::onClientConnected(const QString &ipAddress)
{
    ipAddresses.append(ipAddress);
    emit sigClientConnectedChanged();
}

void QWebGLClientMonitor::onClientDisconnected(const QString &ipAddress)
{
    // One entry per connection: remove exactly the entry of the client that
    // left, keeping the entries of clients that share the same address.
    ipAddresses.removeOne(ipAddress);
    emit sigClientConnectedChanged();
}

QT_END_NAMESPACE