#ifndef QWEBGLCLIENTMONITOR_H
#define QWEBGLCLIENTMONITOR_H

#include "qwebglclientmonitor_export.h"

#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>

QT_BEGIN_NAMESPACE

// Keeps track of the browser clients connected to the qwebgl platform
// plugin and exposes them to the hosting application. The application
// obtains the monitor from the plugin's native interface:
//
//     auto *monitor = static_cast<QWebGLClientMonitor *>(QGuiApplication::platformNativeInterface()
//                                                         ->nativeResourceForIntegration("webglClientMonitor"));
//
// The monitor class lives in the qwebglclientmonitor library that both
// the plugin and the application link against, so the application
// connects to sigClientConnectedChanged() with the compiler-checked
// function pointer syntax and reads clientIpAddresses() directly.
//
// The monitor lives on the main thread. The plugin feeds it from the
// websocket server thread through queued invocations of the onClient...
// slots, so the property and the signal are always observed on the main
// thread.
class QWEBGLCLIENTMONITOR_EXPORT QWebGLClientMonitor : public QObject
{
    Q_OBJECT
    //! The address of every connected client, one entry per connection (the
    //! same address can appear twice while two clients share it).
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