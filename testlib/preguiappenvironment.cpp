#include "preguiappenvironment.h"
#include <QString>
#include <QDir>

void PreGuiAppEnvironment::setEnvironment(int port)
{
    // In-process as the platform app: env must be set before QGuiApplication.
    // Port differs from test_webgl's so both can run in parallel.
    qputenv("QT_QPA_PLATFORM", QString("webgl:port=%1").arg(port).toLatin1());
#ifdef WEBGL_PLUGINS_DIR
    if (qEnvironmentVariableIsEmpty("QT_PLUGIN_PATH")) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            qputenv("QT_PLUGIN_PATH", pluginsDir.toLocal8Bit());
    }
#endif

}
