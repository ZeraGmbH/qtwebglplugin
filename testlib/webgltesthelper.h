#ifndef WEBGLTESTHELPER_H
#define WEBGLTESTHELPER_H

#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QtGui/qopengl.h>
#include <QNetworkAccessManager>
#include <QSignalSpy>
#include <QtTest/qtestcase.h>
#include <QWebSocket>

// Emulates the browser client: starts the app under test (qmlscene with
// QT_QPA_PLATFORM=webgl), parses GL commands and answers queries.
class WebGLTestHelper : public QObject
{
    Q_OBJECT

public:
    explicit WebGLTestHelper(QObject *parent = nullptr);
    ~WebGLTestHelper() override;

    // Start the app and connect as a browser would; false on failure.
    bool start(const QString &sceneFile, quint16 port);
    // Kill the app and close the browser connection.
    void stop();
    // Re-establish the browser connection (page reload); app keeps running.
    bool reconnect();

    void sendMouseClick(quint32 x, quint32 y, int winId);
    void sendTextMessage(const QString &message);
    bool findSwapBuffers(const QSignalSpy &spy);
    // Parse a binary message as live traffic is; tests feed synthetic ones.
    void parseBinaryMessage(const QByteArray &data);

    // The winId of the context the server most recently made current, or -1.
    int currentWinId() const;
    bool hasTextures() const;

    // Protocol state observed across messages; reset by start().
    QStringList functions;
    QSet<QString> commandHistory;
    QSet<QString> queryHistory;
    int maxRecordsPerMessage = 0;
    int lastSwapBuffersId = -1;
    bool skipNextSwapBuffers = false;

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

    // Server allocates glGen*/glCreate* ids (dense per context, from 1).
    // Register in arrival order so pointer() (id -> index + 1) stays valid.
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
        const QVariantList ids = parameters.value(0).toList();
        for (const QVariant &id : ids) {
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

    // QProcess that dies with this process (Linux: PDEATHSIG set in the
    // child before exec), so a killed/cancelled test run cannot orphan
    // qmlscene and hold its port.
    class ChildProcess : public QProcess
    {
    protected:
        void setupChildProcess() override;
    };

    QNetworkAccessManager manager;
    QWebSocket webSocket;
    ChildProcess process;
    qintptr websocketPort = 0;
    QElapsedTimer eventClock;
};

#endif // WEBGLTESTHELPER_H