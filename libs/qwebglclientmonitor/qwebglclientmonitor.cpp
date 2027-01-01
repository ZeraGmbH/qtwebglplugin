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
    ipAddresses.removeOne(ipAddress);
    emit sigClientConnectedChanged();
}

QT_END_NAMESPACE