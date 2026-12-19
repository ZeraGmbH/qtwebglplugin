#ifndef QWEBGLCLIENTMONITOR_H
#define QWEBGLCLIENTMONITOR_H

#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>

QT_BEGIN_NAMESPACE

// Keeps track of the browser clients connected to the qwebgl platform
// plugin and exposes them to the hosting application. The application
// obtains the monitor from the plugin's native interface:
//
//     auto *monitor = static_cast<QObject *>(QGuiApplication::platformNativeInterface()
//                                                ->nativeResourceForIntegration("webglClientMonitor"));
//
// Because the plugin is a loadable module that the application does not
// link against, the application connects to sigClientConnectedChanged()
// with the string-based SIGNAL() macro (or watches the property through
// QMetaObject) and reads clientIpAddresses through the property.
//
// The monitor lives on the main thread. The plugin feeds it from the
// websocket server thread through queued invocations of the onClient...
// slots, so the property and the signal are always observed on the main
// thread.
class QWebGLClientMonitor : public QObject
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