#ifndef QWEBGLCLIENTMONITOR_H
#define QWEBGLCLIENTMONITOR_H

#include "qwebglclientmonitor_export.h"

#include <QObject>
#include <QStringList>

QT_BEGIN_NAMESPACE

// Browser clients connected to the qwebgl plugin, exposed via the
// native interface:
//
//     auto *monitor = static_cast<QWebGLClientMonitor *>(
//         QGuiApplication::platformNativeInterface()
//             ->nativeResourceForIntegration("webglClientMonitor"));
//
// Lives on the main thread; fed from the websocket thread via queued
// invocations of the onClient... slots.
class QWEBGLCLIENTMONITOR_EXPORT QWebGLClientMonitor : public QObject
{
    Q_OBJECT
    //! Address of every connected client, one entry per connection.
    Q_PROPERTY(QStringList clientIpAddresses READ clientIpAddresses NOTIFY sigClientConnectedChanged)
public:
    explicit QWebGLClientMonitor(QObject *parent = nullptr);

    QStringList clientIpAddresses() const;

public slots:
    void onClientConnected(const QString &ipAddress);
    void onClientDisconnected(const QString &ipAddress);

signals:
    void sigClientConnectedChanged();

private:
    QStringList ipAddresses;
};

QT_END_NAMESPACE

#endif // QWEBGLCLIENTMONITOR_H