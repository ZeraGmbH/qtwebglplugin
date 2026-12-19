#ifndef WEBGLTESTHELPER_H
#define WEBGLTESTHELPER_H

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qset.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qopengl.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtTest/qsignalspy.h>
#include <QtTest/qtestcase.h>
#include <QtWebSockets/qwebsocket.h>

// Emulates the browser client of the qwebgl platform plugin: it starts the
// application under test (qmlscene with QT_QPA_PLATFORM=webgl), connects to
// it over websocket, parses the GL commands it receives and answers the
// queries that expect a response. The integration tests drive a scene through
// this helper and assert on the observed protocol state and signals.
class WebGLTestHelper : public QObject
{
    Q_OBJECT

public:
    explicit WebGLTestHelper(QObject *parent = nullptr);

    // Starts the application under test and connects to it as a browser
    // would. Fails (with a reason logged) when the port is occupied, the
    // application cannot be started, or the connection cannot be set up.
    bool start(const QString &sceneFile, quint16 port);
    // Kills the application and closes the browser connection.
    void stop();
    // Closes the browser connection and re-establishes it; the application
    // keeps running (simulates a browser page reload).
    bool reconnect();

    void sendMouseClick(quint32 x, quint32 y, int winId);
    void sendTextMessage(const QString &message);
    bool findSwapBuffers(const QSignalSpy &spy);
    // Parses a binary message the way live traffic is parsed; exposed so
    // tests can feed it synthetic messages.
    void parseBinaryMessage(const QByteArray &data);

    // The winId of the context the server most recently made current, or -1.
    int currentWinId() const;
    bool hasTextures() const;

    // Protocol state observed across messages; reset by start().
    QStringList functions;            // functions the server supports (connect message)
    QSet<QString> commandHistory;     // functions that arrived without a response id
    QSet<QString> queryHistory;       // functions that arrived with a response id
    int maxRecordsPerMessage = 0;     // largest record batch seen in one message
    int lastSwapBuffersId = -1;       // id of the most recent swapBuffers query
    bool skipNextSwapBuffers = false; // deliberately leave one swapBuffers response out

signals:
    void command(const QString &name, const QVariantList &parameters);
    void queryCommand(const QString &name, int id, const QVariantList &parameters);

private slots:
    void parseTextMessage(const QString &text);

private:
    struct GLObject {};

    struct Buffer : GLObject {};
    struct Shader : GLObject
    {
        Shader(GLuint type = GL_INVALID_VALUE) : type(type) {}
        GLuint type;
        QString source;
        bool compiled = false;
    };

    struct Program : GLObject
    {
        QMap<GLuint, Shader *> attached;
        bool linked = false;
    };

    struct Texture : GLObject {};
    struct Framebuffer : GLObject {};
    struct Renderbuffer : GLObject {};

    struct Context
    {
        Context(int winId = -1) : winId(winId) {}

        int winId;
        Buffer *arrayBuffer = nullptr;
        Buffer *elementArrayBuffer = nullptr;
        Program *program = nullptr;
    };

    bool connectToBrowser();
    void sendMouseEvent(Qt::MouseButtons buttons, quint32 x, quint32 y, int winId);
    void resetContextState();
    bool parseGlRecord(const QByteArray &data, QDataStream &stream, quint32 &offset, quint32 recordEnd);

    template <typename Struct>
    Struct *pointer(const QVariant &id, QList<Struct> &container)
    {
        const auto handle = id.toInt();
        if (handle > 0 && handle <= container.size())
            return &container[handle - 1];
        return nullptr;
    }

    // The glGen*/glCreate* commands now carry the ids the server allocated
    // (dense per context, starting at 1; see QWebGLContextPrivate). Register
    // the objects in arrival order so that pointer() (id -> index + 1) stays
    // valid; a non-dense id means server and test disagree about the protocol.
    template <typename Struct>
    void registerAllocatedId(const QVariantList &parameters, QList<Struct> &container)
    {
        const auto id = parameters.value(0).toUInt();
        if (int(id) != container.size() + 1) {
            QTest::qFail(qPrintable(QStringLiteral("Allocated id %1 does not continue the dense sequence (expected %2)")
                                        .arg(id).arg(container.size() + 1)),
                         __FILE__, __LINE__);
            return;
        }
        container.append(Struct{});
    }

    template <typename Struct>
    void registerAllocatedIds(const QVariantList &parameters, QList<Struct> &container)
    {
        for (const auto &id : parameters.value(0).toList()) {
            if (int(id.toUInt()) != container.size() + 1) {
                QTest::qFail(qPrintable(QStringLiteral("Allocated id %1 does not continue the dense sequence (expected %2)")
                                            .arg(id.toUInt()).arg(container.size() + 1)),
                             __FILE__, __LINE__);
                return;
            }
            container.append(Struct{});
        }
    }

    QList<Context> contexts;
    QList<Buffer> buffers;
    QList<Program> programs;
    QList<Shader> shaders;
    QList<Texture> textures;
    QList<Framebuffer> framebuffers;
    QList<Renderbuffer> renderbuffers;
    Context *currentContext = nullptr;

    QNetworkAccessManager manager;
    QWebSocket webSocket;
    QProcess process;
    qintptr websocketPort = 0;
    QElapsedTimer eventClock;
};

#endif // WEBGLTESTHELPER_H