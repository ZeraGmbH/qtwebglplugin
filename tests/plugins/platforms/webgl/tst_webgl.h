#ifndef TST_WEBGL_H
#define TST_WEBGL_H

#include <QtTest/qtest.h>
#include <QtTest/qsignalspy.h>
#include <QtGui/qopengl.h>
#include <QtCore/qset.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtWebSockets/qwebsocket.h>
#include <QtCore/qprocess.h>

class tst_WebGL : public QObject
{
    Q_OBJECT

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

    QList<Context> contexts;
    QList<Buffer> buffers;
    QList<Program> programs;
    QList<Shader> shaders;
    QList<Texture> textures;
    QList<Framebuffer> framebuffers;
    QList<Renderbuffer> renderbuffers;
    Context *currentContext = nullptr;

    // Protocol state observed across messages; reset per test in init().
    QSet<QString> commandHistory;     // functions that arrived without a response id
    QSet<QString> queryHistory;       // functions that arrived with a response id
    int maxRecordsPerMessage = 0;     // largest record batch seen in one message
    int lastSwapBuffersId = -1;       // id of the most recent swapBuffers query
    bool skipNextSwapBuffers = false; // deliberately leave one swapBuffers response out

    QNetworkAccessManager manager;
    QWebSocket webSocket;
    QStringList functions;
    QProcess process;
    qintptr websocketPort;
    QElapsedTimer eventClock;

    void connectToQmlScene();
    void sendMouseEvent(Qt::MouseButtons buttons, quint32 x, quint32 y, int winId);
    void sendMouseClick(quint32 x, quint32 y, int winId);
    void resetContextState();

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

    bool findSwapBuffers(const QSignalSpy &spy);
    bool parseGlRecord(const QByteArray &data, QDataStream &stream, quint32 &offset, quint32 recordEnd);

signals:
    void command(const QString &name, const QVariantList &parameters);
    void queryCommand(const QString &name, int id, const QVariantList &parameters);

public slots:
    void parseTextMessage(const QString &text);
    void parseBinaryMessage(const QByteArray &data);

private slots:
    void initTestCase();

    void init();
    void cleanup();

    void checkFunctionCount_data();
    void checkFunctionCount();

    void waitForSwapBuffers_data();
    void waitForSwapBuffers();

    void reload_data();
    void reload();

    void update_data();
    void update();

    void checkRecordFraming_data();
    void checkRecordFraming();

    void checkCommandBatching_data();
    void checkCommandBatching();

    void checkServerAllocatedObjectIds_data();
    void checkServerAllocatedObjectIds();

    void checkStaleResponseIgnored_data();
    void checkStaleResponseIgnored();

    void checkMissingResponseSurvived_data();
    void checkMissingResponseSurvived();

    void checkNoCacheHeaders_data();
    void checkNoCacheHeaders();
};
#endif // TST_WEBGL_H
