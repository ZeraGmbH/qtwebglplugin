/****************************************************************************
**
** Copyright (C) 2018 The Qt Company Ltd.
** Contact: https://www.qt.io/licensing/
**
** This file is part of the Qt WebGL module of the Qt Toolkit.
**
** $QT_BEGIN_LICENSE:GPL$
** Commercial License Usage
** Licensees holding valid commercial Qt licenses may use this file in
** accordance with the commercial license agreement provided with the
** Software or, alternatively, in accordance with the terms contained in
** a written agreement between you and The Qt Company. For licensing terms
** and conditions see https://www.qt.io/terms-conditions. For further
** information use the contact form at https://www.qt.io/contact-us.
**
** GNU General Public License Usage
** Alternatively, this file may be used under the terms of the GNU
** General Public License version 3 or (at your option) any later version
** approved by the KDE Free Qt Foundation. The licenses are as published by
** the Free Software Foundation and appearing in the file LICENSE.GPL3
** included in the packaging of this file. Please review the following
** information to ensure the GNU General Public License requirements will
** be met: https://www.gnu.org/licenses/gpl-3.0.html.
**
** $QT_END_LICENSE$
**
****************************************************************************/

#include <QtTest/qtest.h>
#include <QtTest/qsignalspy.h>

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qlibraryinfo.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qset.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qopengl.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtWebSockets/qwebsocket.h>

#include <algorithm>
#include <limits>

#include "parameters.h"

#define PORT 29836
#define PORTSTRING QT_STRINGIFY(PORT)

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

void tst_WebGL::connectToQmlScene()
{
    const QJsonDocument connectMessage {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("connect") },
            { QLatin1String("width"), 1920 },
            { QLatin1String("height"), 1080 },
            { QLatin1String("physicalWidth"), 531.3 },
            { QLatin1String("physicalHeight"), 298.9 }
        }
    };

    QSignalSpy connected(&webSocket, &QWebSocket::connected);
    webSocket.open(QUrl(QString::fromLatin1("ws://localhost:%1").arg(websocketPort)));
    QVERIFY(connected.wait());
    webSocket.sendTextMessage(connectMessage.toJson());
    QVERIFY(webSocket.state() == QAbstractSocket::ConnectedState);
}

void tst_WebGL::sendMouseEvent(Qt::MouseButtons buttons, quint32 x, quint32 y, const int winId)
{
    const QJsonDocument message {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("mouse") },
            { QLatin1String("buttons"), int(buttons) },
            { QLatin1String("layerX"), int(x) },
            { QLatin1String("layerY"), int(y) },
            { QLatin1String("clientX"), int(x) },
            { QLatin1String("clientY"), int(y) },
            // The server parses this with QString::toULong(): epoch
            // milliseconds overflow 32-bit unsigned long (e.g. on ARM) and
            // arrive as 0, which made every second click look like a double
            // click. Send small timestamps relative to page load instead,
            // like the browser client does.
            { QLatin1String("time"), QString::number(eventClock.elapsed()) },
            { QLatin1String("name"), winId }
        }
    };
    webSocket.sendTextMessage(message.toJson());
}

// The server creates a fresh context for every (re)connection: its object id
// counters restart at 1, so the id -> index mapping built from the
// server-allocated ids has to start over.
void tst_WebGL::resetContextState()
{
    contexts.clear();
    buffers.clear();
    programs.clear();
    shaders.clear();
    textures.clear();
    framebuffers.clear();
    renderbuffers.clear();
    currentContext = nullptr;
}

void tst_WebGL::sendMouseClick(quint32 x, quint32 y, int winId)
{
    sendMouseEvent(Qt::LeftButton, x, y, winId);
    sendMouseEvent(Qt::NoButton, x, y, winId);
}

bool tst_WebGL::findSwapBuffers(const QSignalSpy &spy)
{
    return std::find_if(spy.cbegin(), spy.cend(), [](const QList<QVariant> &list) {
        // Our connect message changed the scene's size, forcing a swapBuffers() call.
        return list.first() == QLatin1String("swapBuffers");
    }) != spy.cend();
}

void tst_WebGL::parseTextMessage(const QString &text)
{
    const auto document = QJsonDocument::fromJson(text.toUtf8());

    if (document["type"].toString() == "connect") {
        const auto supportedFunctions = document["supportedFunctions"].toArray();
        functions.clear();
        for (const auto &function : supportedFunctions)
            functions.append(function.toString());
    } else if (document["type"] == "create_canvas") {
        const QJsonDocument defaultValuesMessage {
            QJsonObject {
                { QLatin1String("type"), QLatin1String("default_context_parameters") },
                { QString::number(GL_EXTENSIONS),
                            QLatin1String("GL_OES_element_index_uint "
                                          "GL_OES_standard_derivatives "
                                          "GL_OES_depth_texture GL_OES_packed_depth_stencil") },
                { QString::number(GL_BLEND), false },
                { QString::number(GL_DEPTH_TEST), false },
                { QString::number(GL_MAX_TEXTURE_SIZE), 512 },
                { QString::number(GL_MAX_VERTEX_ATTRIBS), 16},
                { QString::number(GL_RENDERER), "Test WebGL"},
                { QString::number(GL_SCISSOR_TEST), false },
                { QString::number(GL_STENCIL_TEST), false },
                { QString::number(GL_UNPACK_ALIGNMENT), 4 },
                { QString::number(GL_VENDOR), "Qt" },
                { QString::number(GL_VERSION), "WebGL 1.0" },
                { QString::number(GL_VIEWPORT), QJsonArray{ 0, 0, 640, 480 } },
                { QLatin1String("name"), document["winId"] }
            },
        };
        webSocket.sendTextMessage(defaultValuesMessage.toJson());
        resetContextState();
        contexts.append(Context(document["winId"].toInt()));
    }
}

// Must mirror the server's blocking set exactly: the postEventAndQuery()
// functions in qwebglcontext.cpp plus swapBuffers (which waits with
// createEvent(..., wait=true)). Records for these functions carry a response
// id; if the two sets diverge, the id bytes get parsed as parameters and the
// whole record stream desynchronizes.
// createProgram, createShader, genBuffers, genFramebuffers,
// genRenderbuffers and genTextures are deliberately absent: their ids are
// now allocated server-side and travel with the (non-blocking) command.
static const QSet<QString> &commandsNeedingResponse()
{
    static const QSet<QString> set {
        QLatin1String("checkFramebufferStatus"),
        QLatin1String("getActiveAttrib"),
        QLatin1String("getActiveUniform"),
        QLatin1String("getAttachedShaders"),
        QLatin1String("getAttribLocation"),
        QLatin1String("getBooleanv"),
        QLatin1String("getBufferParameteriv"),
        QLatin1String("getError"),
        QLatin1String("getFramebufferAttachmentParameteriv"),
        QLatin1String("getIntegerv"),
        QLatin1String("getParameter"),
        QLatin1String("getProgramInfoLog"),
        QLatin1String("getProgramiv"),
        QLatin1String("getRenderbufferParameteriv"),
        QLatin1String("getShaderInfoLog"),
        QLatin1String("getShaderPrecisionFormat"),
        QLatin1String("getShaderSource"),
        QLatin1String("getShaderiv"),
        QLatin1String("getString"),
        QLatin1String("getTexParameterfv"),
        QLatin1String("getTexParameteriv"),
        QLatin1String("getUniformfv"),
        QLatin1String("getUniformLocation"),
        QLatin1String("getUniformiv"),
        QLatin1String("getVertexAttribfv"),
        QLatin1String("getVertexAttribiv"),
        QLatin1String("isBuffer"),
        QLatin1String("isEnabled"),
        QLatin1String("isFramebuffer"),
        QLatin1String("isProgram"),
        QLatin1String("isRenderbuffer"),
        QLatin1String("isShader"),
        QLatin1String("isTexture"),
        QLatin1String("readPixels"),
        QLatin1String("swapBuffers")
    };
    return set;
}

// The server batches GL commands: one websocket message contains a sequence
// of length-prefixed records [quint32 recordSize][record], so that a frame's
// commands reach the client in one burst. Split them up and parse each one.
// This function gets called inside a QTRY_* that is subject to
// a QEXPECT_FAIL, which treats QCOMPARE and QVERIFY
// specially, so we have to avoid using those.
void tst_WebGL::parseBinaryMessage(const QByteArray &data)
{
    QDataStream stream(data);
    quint32 offset = 0;
    int recordCount = 0;
    while (offset + 4 <= quint32(data.size())) {
        quint32 recordSize = 0;
        stream >> recordSize;
        offset += sizeof(recordSize);
        const quint32 recordEnd = offset + recordSize;
        if (recordSize == 0 || recordEnd > quint32(data.size())) {
            QTest::qFail(qPrintable(QStringLiteral("Invalid record size %1 at offset %2 (message is %3 bytes)")
                                    .arg(recordSize).arg(offset - 4).arg(data.size())),
                         __FILE__, __LINE__);
            return;
        }
        if (!parseGlRecord(data, stream, offset, recordEnd))
            return;
        ++recordCount;
    }
    maxRecordsPerMessage = qMax(maxRecordsPerMessage, recordCount);
}

// Parses one record of a (possibly batched) message: function index,
// optional response id, parameters and the end-of-record magic. Returns
// false on protocol violations, which have been reported already.
bool tst_WebGL::parseGlRecord(const QByteArray &data, QDataStream &stream,
                              quint32 &offset, quint32 recordEnd)
{
    QString function;
    int id = -1;
    {
        quint8 functionIndex = 0;
        stream >> functionIndex;
        offset += sizeof(functionIndex);
        if (functionIndex >= quint8(functions.size())) {
            QTest::qFail(qPrintable(QStringLiteral("Function index %1 out of range (table has %2 entries)")
                                    .arg(functionIndex).arg(functions.size())),
                         __FILE__, __LINE__);
            return false;
        }
        function = functions[functionIndex];
        if (commandsNeedingResponse().contains(function)) {
            // Blocking commands carry the id the server waits for; records
            // without an id would otherwise desynchronize the stream.
            stream >> id;
            offset += sizeof(quint32);
        }
    }
    const auto parameters = Parameters::readUntil(data, stream, offset, recordEnd);
    {
        quint32 magic = 0;
        stream >> magic;
        offset += sizeof(magic);
        if (magic != 0xbaadf00d) {
            QTest::qFail(qPrintable(QStringLiteral("Magic token is 0x%1 not 0x%2")
                             .arg(magic, 0, 16).arg(0xbaadf00d, 0, 16)),
                         __FILE__, __LINE__);
            return false;
        }
    }
    if (offset != recordEnd) {
        QTest::qFail(qPrintable(QStringLiteral("Record ends at %1, expected %2")
                                .arg(offset).arg(recordEnd)),
                     __FILE__, __LINE__);
        return false;
    }

    if (id == -1) {
        commandHistory.insert(function);
        emit command(function, parameters);

        if (function == "attachShader") {
            const auto shader = pointer(parameters[1], shaders);
            if (!shader) {
                QTest::qFail("Null pointer", __FILE__, __LINE__);
                return false;
            }
            auto program = pointer(parameters[0], programs);
            if (!program) {
                QTest::qFail("Null pointer", __FILE__, __LINE__);
                return false;
            }
            program->attached[shader->type] = shader;
        } else if (function == "bindBuffer") {
            if (!currentContext) {
                QTest::qFail("bindBuffer without a current context", __FILE__, __LINE__);
                return false;
            }
            auto buffer = pointer(parameters[1], buffers);
            if (parameters[0].toUInt() == GL_ARRAY_BUFFER)
                currentContext->arrayBuffer = buffer;
            else if (parameters[0].toUInt() == GL_ELEMENT_ARRAY_BUFFER)
                currentContext->elementArrayBuffer = buffer;
            else
                QTest::qFail("Unsupported buffer type", __FILE__, __LINE__);
        } else if (function == "compileShader") {
            auto shader = pointer(parameters[0], shaders);
            if (!shader) {
                QTest::qFail("Null pointer", __FILE__, __LINE__);
                return false;
            }
            shader->compiled = true;
        } else if (function == "linkProgram") {
            auto program = pointer(parameters[0], programs);
            if (!program) {
                QTest::qFail("Null pointer", __FILE__, __LINE__);
                return false;
            }
            program->linked = true;
        } else if (function == "shaderSource") {
            auto shader = pointer(parameters[0], shaders);
            if (!shader) {
                QTest::qFail("Null pointer", __FILE__, __LINE__);
                return false;
            }
            shader->source = parameters[1].toString();
        } else if (function == "makeCurrent") {
            // parameters: [context id, width, height, winId]. Match the
            // context registered for this window by winId value: winIds keep
            // increasing across reconnects, so they are not list indexes.
            // doneCurrent() arrives as makeCurrent with winId 0 and clears
            // the current context again.
            const auto winId = parameters.value(3).toInt();
            currentContext = nullptr;
            for (auto &context : contexts) {
                if (context.winId == winId) {
                    currentContext = &context;
                    break;
                }
            }
        } else if (function == "useProgram") {
            if (!currentContext) {
                QTest::qFail("useProgram without a current context", __FILE__, __LINE__);
                return false;
            }
            currentContext->program = pointer(parameters[0], programs);
        } else if (function == "createProgram") {
            registerAllocatedId(parameters, programs);
        } else if (function == "createShader") {
            // parameters: [type, id]
            const auto shaderId = parameters.value(1).toUInt();
            if (int(shaderId) != shaders.size() + 1) {
                QTest::qFail(qPrintable(QStringLiteral("createShader id %1 does not continue the dense sequence (expected %2)")
                                        .arg(shaderId).arg(shaders.size() + 1)),
                             __FILE__, __LINE__);
            } else {
                shaders.append(Shader(parameters.value(0).toUInt()));
            }
        } else if (function == "genBuffers") {
            registerAllocatedIds(parameters, buffers);
        } else if (function == "genFramebuffers") {
            registerAllocatedIds(parameters, framebuffers);
        } else if (function == "genRenderbuffers") {
            registerAllocatedIds(parameters, renderbuffers);
        } else if (function == "genTextures") {
            registerAllocatedIds(parameters, textures);
        }
    } else {
        queryHistory.insert(function);
        emit queryCommand(function, id, parameters);

        QJsonValue retval;

        if (function == "getError") {
            retval = "";
        } else if (function == "getProgramiv") {
            const auto program = pointer(parameters[0], programs);
            retval = program ? program->linked : false;
        } else if (function == "getShaderiv") {
            const auto shader = pointer(parameters[0], shaders);
            retval = shader ? shader->compiled : false;
        } else if (function == "getUniformLocation") {
            const auto program = currentContext ? currentContext->program : nullptr;
            QString source;
            if (program) {
                const auto vertex = program->attached.constFind(GL_VERTEX_SHADER);
                if (vertex != program->attached.constEnd())
                    source += (*vertex)->source;
                const auto fragment = program->attached.constFind(GL_FRAGMENT_SHADER);
                if (fragment != program->attached.constEnd())
                    source += (*fragment)->source;
            }
            const QRegularExpression rx(R"rx(uniform +(?:(?:high|medium|low)p +)?\w+ +(\w+) *;)rx");
            auto m = rx.globalMatch(source);
            for (int i = 0; m.hasNext() && retval.isNull(); ++i) {
                if (m.next().captured(1) == parameters.value(1).toString())
                    retval = i;
            }
            if (retval.isNull())
                // Not found (or no program yet): answer 0 instead of null so
                // that the server does not stall for the response timeout.
                retval = QJsonValue(0);
        } else if (function == "swapBuffers") {
            lastSwapBuffersId = id;
            if (skipNextSwapBuffers) {
                // Deliberately leave this response out: the server waits 1000
                // ms for it, gives up and continues. A late answer for this
                // id is then ignored as stale.
                skipNextSwapBuffers = false;
                return true;
            }
            // The value is never read (the server only waits to be woken
            // up), so null is fine here - unlike for the other queries,
            // where a null value would be treated as "not answered yet".
        } else {
            // Unemulated blocking call: answer with a non-null value and keep
            // the stream flowing. JSON null maps to a null QVariant, which the
            // server's wait loop treats as "no answer yet" and spins for the
            // full response timeout (5 s by default).
            qWarning("tst_WebGL: unhandled query '%s' (id %d), answering 0",
                     qPrintable(function), id);
            retval = QJsonValue(0);
        }
        const QJsonDocument answer {
            QJsonObject {
                { QLatin1String("type"), QLatin1String("gl_response") },
                { QLatin1String("id"), id },
                { QLatin1String("value"), retval }
            }
        };
        webSocket.sendTextMessage(answer.toJson());
    }
    return true;
}

void tst_WebGL::initTestCase()
{
    connect(&webSocket, &QWebSocket::binaryMessageReceived, this, &tst_WebGL::parseBinaryMessage);
    connect(&webSocket, &QWebSocket::textMessageReceived, this, &tst_WebGL::parseTextMessage);
    eventClock.start();

}

void tst_WebGL::init()
{
    QFETCH(QString, scene);

    resetContextState();
    commandHistory.clear();
    queryHistory.clear();
    maxRecordsPerMessage = 0;
    lastSwapBuffersId = -1;
    skipNextSwapBuffers = false;

    const auto tryToConnect = [=](quint16 port = PORT) {
        QTcpSocket socket;
        socket.connectToHost("localhost", port);
        QTRY_LOOP_IMPL(socket.state() == QTcpSocket::ConnectedState ||
                       socket.state() == QTcpSocket::UnconnectedState, 1000, 50);
        return socket.state() == QTcpSocket::ConnectedState;
    };

    QVERIFY2(!tryToConnect(), "An application is listening on port " PORTSTRING);

    QString executableName = QLatin1String("qmlscene");
#if defined(Q_OS_WIN)
    executableName += QString::fromLatin1(".exe");
#endif

    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setProgram(QLibraryInfo::location(QLibraryInfo::BinariesPath) + QChar('/')
                       + executableName);
    process.setArguments(QStringList { QDir::toNativeSeparators(scene) });
    // Make the webgl platform plugin discoverable by the qmlscene child
    // process: the plugin is built into <build>/plugins, four levels above
    // this test's build directory. An explicitly provided QT_PLUGIN_PATH
    // (e.g. from a run configuration) takes precedence.
    QStringList environment = QProcess::systemEnvironment();
    const bool hasPluginPath = std::any_of(environment.cbegin(), environment.cend(),
                                           [](const QString &entry) {
                                               return entry.startsWith(QLatin1String("QT_PLUGIN_PATH="));
                                           });
#ifdef QT_TESTCASE_BUILDDIR
    if (!hasPluginPath) {
        const QString pluginsDir = QDir::cleanPath(
                    QString::fromLatin1(QT_TESTCASE_BUILDDIR)
                    + QLatin1String("/../../../../plugins"));
        if (QDir(pluginsDir).exists())
            environment << QLatin1String("QT_PLUGIN_PATH=") + pluginsDir;
    }
#endif
    environment << QStringLiteral("QT_QPA_PLATFORM=webgl:port=") + QLatin1String(PORTSTRING);
    process.setEnvironment(environment);
    process.start();
    process.waitForStarted();
    QVERIFY(process.isOpen());
#if defined(QT_DEBUG)
    connect(&process, &QProcess::readyReadStandardOutput, [=]() {
        while (process.bytesAvailable())
            qDebug() << process.pid() << process.readLine();
    });
#endif // defined(QT_DEBUG)
    QTRY_VERIFY(tryToConnect());

    auto reply = manager.get(QNetworkRequest(QUrl("http://localhost:" PORTSTRING "/webqt.js")));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    QTRY_VERIFY(!replyFinishedSpy.isEmpty());
    reply->readLine();
    const auto portString = reply->readLine().trimmed();
    QVERIFY(portString.size());
    const QRegularExpression rx("var port = (\\d+);");
    const auto match = rx.match(portString);
    QVERIFY(!match.captured(1).isEmpty());
    QVERIFY(match.captured(1).toUInt() <= std::numeric_limits<quint16>::max());
    websocketPort = match.captured(1).toInt();

    QVERIFY(websocketPort != 0);

    connectToQmlScene();
}

void tst_WebGL::cleanup()
{
    webSocket.close();

    process.kill();
    process.waitForFinished();
}

void tst_WebGL::checkFunctionCount_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

void tst_WebGL::checkFunctionCount()
{
    QCOMPARE(functions.size(), 147);
}

void tst_WebGL::waitForSwapBuffers_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

void tst_WebGL::waitForSwapBuffers()
{
    QSignalSpy spy(this, &tst_WebGL::queryCommand);
    QTRY_VERIFY(findSwapBuffers(spy));
}

void tst_WebGL::reload_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");;
}

void tst_WebGL::reload()
{
    for (int i = 0; i < 2; ++i) {
        QSignalSpy spy(this, &tst_WebGL::queryCommand);
        QTRY_VERIFY(findSwapBuffers(spy));
        QVERIFY(!QTest::currentTestFailed());
        webSocket.close();
        connectToQmlScene();
        QVERIFY(!QTest::currentTestFailed());
    }
}

void tst_WebGL::update_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

void tst_WebGL::update()
{
    {
        QSignalSpy spy(this, &tst_WebGL::queryCommand);
        QTRY_VERIFY(findSwapBuffers(spy));
        QVERIFY(!QTest::currentTestFailed());
    }
    sendMouseClick(0, 0, currentContext->winId);
    {
        QSignalSpy spy(this, &tst_WebGL::queryCommand);
        QTRY_VERIFY(findSwapBuffers(spy));
    }
}

void tst_WebGL::checkRecordFraming_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

// Documentation: the parser must split a batched message into individual
// records exactly the way the server serializes them (see
// QWebGLWebSocketServer::serializeGlCommand): [quint32 recordSize][record],
// where a record is a function index, an optional response id, typed
// parameters and the 0xbaadf00d end-of-record magic.
void tst_WebGL::checkRecordFraming()
{
    QByteArray message;
    const auto appendRecord = [&message, this](const QString &function, bool blocking,
                                               quint32 id, const QVariantList &parameters) {
        QByteArray record;
        {
            QDataStream stream(&record, QIODevice::WriteOnly);
            stream << quint8(functions.indexOf(function));
            if (blocking)
                stream << id;
            for (const auto &parameter : parameters) {
                if (parameter.type() == QVariant::Int) {
                    stream << (quint8)'i' << parameter.toInt();
                } else if (parameter.type() == QVariant::String) {
                    stream << (quint8)'s' << parameter.toString().toUtf8();
                } else {
                    QFAIL("Unsupported synthetic parameter type");
                }
            }
            stream << (quint32)0xbaadf00d;
        }
        // A QDataStream constructed on a QByteArray that already has content
        // positions at the beginning and overwrites it, so the length prefix
        // goes into a fresh buffer first and the record is appended behind it
        // - the same way QWebGLWebSocketServer::queueGlCommand frames records.
        QByteArray framed;
        {
            QDataStream stream(&framed, QIODevice::WriteOnly);
            stream << quint32(record.size());
        }
        framed.append(record);
        message.append(framed);
    };

    // A non-blocking command without parameters, a non-blocking command with
    // parameters and a blocking command - all in one message.
    appendRecord(QLatin1String("finish"), false, 0, {});
    appendRecord(QLatin1String("viewport"), false, 0,
                 { QVariant(int(1)), QVariant(int(2)), QVariant(int(3)), QVariant(int(4)) });
    appendRecord(QLatin1String("getError"), true, 424242, {});

    QSignalSpy commandSpy(this, &tst_WebGL::command);
    QSignalSpy querySpy(this, &tst_WebGL::queryCommand);
    const int commandsBefore = commandSpy.count();
    const int queriesBefore = querySpy.count();

    // Called directly: the whole message is parsed synchronously, so no live
    // traffic can slip between the counts above and the comparisons below.
    parseBinaryMessage(message);

    QCOMPARE(commandSpy.count(), commandsBefore + 2);
    QCOMPARE(querySpy.count(), queriesBefore + 1);
    QCOMPARE(commandSpy.at(commandsBefore)[0].toString(), QLatin1String("finish"));
    QCOMPARE(commandSpy.at(commandsBefore + 1)[0].toString(), QLatin1String("viewport"));
    const auto viewportParameters = commandSpy.at(commandsBefore + 1)[1].toList();
    QCOMPARE(viewportParameters.size(), 4);
    QCOMPARE(viewportParameters.at(0).toInt(), 1);
    QCOMPARE(viewportParameters.at(3).toInt(), 4);
    QCOMPARE(querySpy.at(queriesBefore)[0].toString(), QLatin1String("getError"));
    QCOMPARE(querySpy.at(queriesBefore)[1].toInt(), 424242);
    QVERIFY(maxRecordsPerMessage >= 3);
}

void tst_WebGL::checkCommandBatching_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

// Documentation: the server batches a frame's GL commands into a single
// websocket message (length-prefixed records) instead of sending one message
// per command; commands awaiting a response flush the buffer immediately.
void tst_WebGL::checkCommandBatching()
{
    QTRY_VERIFY_WITH_TIMEOUT(maxRecordsPerMessage >= 2, 10000);
}

void tst_WebGL::checkServerAllocatedObjectIds_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Launcher") << QFINDTESTDATA("launcher.qml");
}

// Documentation: object ids are allocated server-side and travel with the
// creation commands. The glGen*/glCreate* functions must never arrive as
// queries anymore - parsing a response id for them would desynchronize the
// record stream.
void tst_WebGL::checkServerAllocatedObjectIds()
{
    // The launcher's list delegates load images, which forces texture
    // creation.
    QTRY_VERIFY_WITH_TIMEOUT(!textures.isEmpty(), 10000);
    QVERIFY(!QTest::currentTestFailed());

    for (const auto &name : { QLatin1String("createProgram"),
                              QLatin1String("createShader"),
                              QLatin1String("genBuffers"),
                              QLatin1String("genFramebuffers"),
                              QLatin1String("genRenderbuffers"),
                              QLatin1String("genTextures") }) {
        QVERIFY2(!queryHistory.contains(name),
                 qPrintable(name + QLatin1String(" arrived as a query, but its id is allocated server-side now")));
    }
    QVERIFY2(commandHistory.contains(QLatin1String("genTextures")),
             "genTextures never arrived as a command carrying the allocated ids");
}

void tst_WebGL::checkStaleResponseIgnored_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
}

// Documentation: a gl_response for an id the server never asked about (e.g.
// because the client lost sync or the call already timed out) is ignored
// without killing the connection or the rendering.
void tst_WebGL::checkStaleResponseIgnored()
{
    QSignalSpy spy(this, &tst_WebGL::queryCommand);
    QTRY_VERIFY(findSwapBuffers(spy));
    QVERIFY(!QTest::currentTestFailed());
    const int firstSwapId = lastSwapBuffersId;

    const QJsonDocument bogusAnswer {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("gl_response") },
            { QLatin1String("id"), 999999 },
            { QLatin1String("value"), 0 }
        }
    };
    webSocket.sendTextMessage(bogusAnswer.toJson());

    // The next click forces another frame; it must still arrive and be
    // answered normally.
    sendMouseClick(0, 0, currentContext->winId);
    QTRY_VERIFY(lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void tst_WebGL::checkMissingResponseSurvived_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Colors") << QFINDTESTDATA("colors.qml");
}

// Documentation: the server survives a missing swapBuffers response - it
// waits 1000 ms, gives up and continues - and a late answer for the timed-out
// id is ignored as stale instead of desynchronizing the response handling.
void tst_WebGL::checkMissingResponseSurvived()
{
    QSignalSpy spy(this, &tst_WebGL::queryCommand);
    QTRY_VERIFY(findSwapBuffers(spy));
    QVERIFY(!QTest::currentTestFailed());
    const int firstSwapId = lastSwapBuffersId;

    // Drop the response to the next swapBuffers.
    skipNextSwapBuffers = true;
    sendMouseClick(0, 0, currentContext->winId);
    QTRY_VERIFY(lastSwapBuffersId != firstSwapId);
    QVERIFY(!QTest::currentTestFailed());
    const int skippedSwapId = lastSwapBuffersId;

    // Let the server's 1000 ms wait expire, then answer too late: the id has
    // been cleaned up by then, so the answer must be ignored.
    QTest::qWait(1300);
    const QJsonDocument lateAnswer {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("gl_response") },
            { QLatin1String("id"), skippedSwapId },
            { QLatin1String("value"), 0 }
        }
    };
    webSocket.sendTextMessage(lateAnswer.toJson());

    // Resume normal operation: the next click's frame must still arrive and
    // be answered.
    sendMouseClick(0, 0, currentContext->winId);
    QTRY_VERIFY(lastSwapBuffersId != skippedSwapId);
    QVERIFY(!QTest::currentTestFailed());
}

void tst_WebGL::checkNoCacheHeaders_data()
{
    QTest::addColumn<QString>("scene"); // Fetched in tst_WebGL::init
    QTest::newRow("Basic scene") << QFINDTESTDATA("basic_scene.qml");
}

// Documentation: the served files (index.html, webqt.js) are compiled into
// the plugin, so they change whenever the plugin is updated. Without
// no-store the browser may keep a stale copy of the old client, which then
// talks an outdated protocol to the new server.
void tst_WebGL::checkNoCacheHeaders()
{
    for (const auto &path : { QStringLiteral("/"), QStringLiteral("/webqt.js") }) {
        auto reply = manager.get(QNetworkRequest(QUrl(QString("http://localhost:" PORTSTRING) + path)));
        QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
        QTRY_VERIFY(!replyFinishedSpy.isEmpty());
        QVERIFY(reply->error() == QNetworkReply::NoError);
        QCOMPARE(reply->rawHeader("Cache-Control"), QByteArrayLiteral("no-store"));
        reply->deleteLater();
    }
}

QTEST_MAIN(tst_WebGL)

#include "tst_webgl.moc"
