#include "webgltesthelper.h"

#include "parameters.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QRegularExpression>
#include <QNetworkReply>
#include <QTcpSocket>
#include <QTest>

#include <algorithm>
#include <csignal>
#include <limits>

#if defined(Q_OS_LINUX)
#include <sys/prctl.h>
#endif

// Must mirror the server's blocking set exactly (postEventAndQuery() plus
// swapBuffers): records carry a response id, so divergence desynchronizes
// the stream. glGen*/glCreate* are absent: ids are allocated server-side.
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

WebGLTestHelper::WebGLTestHelper(QObject *parent) :
    QObject(parent)
{
    connect(&webSocket, &QWebSocket::binaryMessageReceived,
            this, &WebGLTestHelper::parseBinaryMessage);
    connect(&webSocket, &QWebSocket::textMessageReceived,
            this, &WebGLTestHelper::parseTextMessage);
}

WebGLTestHelper::~WebGLTestHelper()
{
    // Belt and braces: cleanup() is not called when init() fails, so a
    // failed start() must not rely on it alone to kill the child.
    stop();
}

void WebGLTestHelper::ChildProcess::setupChildProcess()
{
    QProcess::setupChildProcess();
#if defined(Q_OS_LINUX)
    // Runs in the child, after fork and before exec: if the test
    // process is cancelled or killed, the kernel kills qmlscene too
    // instead of leaving it orphaned on the test port. Also fires
    // immediately if the parent is already gone when prctl() runs.
    prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
}

bool WebGLTestHelper::start(const QString &sceneFile, quint16 port)
{
    resetContextState();
    commandHistory.clear();
    queryHistory.clear();
    maxRecordsPerMessage = 0;
    lastSwapBuffersId = -1;
    skipNextSwapBuffers = false;
    eventClock.start();

    const auto tryToConnect = [=](quint16 tryPort) {
        QTcpSocket socket;
        socket.connectToHost("localhost", tryPort);
        QTRY_LOOP_IMPL(socket.state() == QAbstractSocket::ConnectedState ||
                       socket.state() == QAbstractSocket::UnconnectedState, 1000, 50);
        return socket.state() == QAbstractSocket::ConnectedState;
    };

    if (tryToConnect(port)) {
        qWarning("WebGLTestHelper::start: an application is already listening on port %d", port);
        return false;
    }

    QString executableName = QLatin1String("qmlscene");
#if defined(Q_OS_WIN)
    executableName += QString::fromLatin1(".exe");
#endif

    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setProgram(QLibraryInfo::location(QLibraryInfo::BinariesPath) + QChar('/')
                       + executableName);
    process.setArguments(QStringList { QDir::toNativeSeparators(sceneFile) });
    // WEBGL_PLUGINS_DIR (build-tree plugins dir) unless QT_PLUGIN_PATH
    // is already set.
    QStringList environment = QProcess::systemEnvironment();
#ifdef WEBGL_PLUGINS_DIR
    const bool hasPluginPath = std::any_of(environment.cbegin(), environment.cend(),
                                           [](const QString &entry) {
                                               return entry.startsWith(QLatin1String("QT_PLUGIN_PATH="));
                                           });
    if (!hasPluginPath) {
        const QString pluginsDir = QString::fromLatin1(WEBGL_PLUGINS_DIR);
        if (QDir(pluginsDir).exists())
            environment << QLatin1String("QT_PLUGIN_PATH=") + pluginsDir;
    }
#endif
    // The fake browser answers create_canvas immediately, and every
    // render wait polls with QTRY_*; skip the production connect
    // delay (1000 ms). Respect an explicit value from the test
    // process's environment.
    const bool hasConnectDelay = std::any_of(environment.cbegin(), environment.cend(),
                                             [](const QString &entry) {
                                                 return entry.startsWith(QLatin1String("QT_WEBGL_CONNECT_DELAY_MS="));
                                             });
    if (!hasConnectDelay)
        environment << QStringLiteral("QT_WEBGL_CONNECT_DELAY_MS=0");
    environment << QStringLiteral("QT_QPA_PLATFORM=webgl:port=") + QString::number(port);
    process.setEnvironment(environment);
    process.start();
    process.waitForStarted();
    // Every failure below must kill the child it just launched: a
    // leaked qmlscene holds the port, so the next test fails the
    // pre-check above with "already listening" and cascades. (Qt Test
    // does not call cleanup() when init() fails, so this cannot be
    // left to cleanup() alone.)
    const auto fail = [&]() {
        stop();
        return false;
    };
    if (!process.isOpen()) {
        qWarning("WebGLTestHelper::start: cannot start %s: %s",
                 qPrintable(process.program()), qPrintable(process.errorString()));
        return fail();
    }
#if defined(QT_DEBUG)
    connect(&process, &QProcess::readyReadStandardOutput, this, [=]() {
        while (process.bytesAvailable())
            qDebug() << process.processId() << process.readLine();
    });
#endif // defined(QT_DEBUG)

    // Retry for 5 s while qmlscene starts and opens the port.
    QElapsedTimer startupWait;
    startupWait.start();
    while (!tryToConnect(port)) {
        if (!process.isOpen() || startupWait.elapsed() > 5000) {
            qWarning("WebGLTestHelper::start: the application did not open port %d", port);
            return fail();
        }
        QTest::qWait(50);
    }

    auto reply = manager.get(QNetworkRequest(QUrl(QString("http://localhost:%1/webqt.js").arg(port))));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    if (!replyFinishedSpy.wait(5000)) {
        qWarning("WebGLTestHelper::start: no answer from the HTTP server on port %d", port);
        return fail();
    }
    reply->readLine();
    const auto portString = reply->readLine().trimmed();
    const QRegularExpression rx("var port = (\\d+);");
    const auto match = rx.match(portString);
    const bool portOk = !match.captured(1).isEmpty()
            && match.captured(1).toUInt() <= std::numeric_limits<quint16>::max();
    if (!portOk) {
        qWarning("WebGLTestHelper::start: cannot parse the websocket port from: %s",
                 qPrintable(portString));
        return fail();
    }
    websocketPort = match.captured(1).toInt();

    if (!connectToBrowser())
        return fail();
    return true;
}

void WebGLTestHelper::stop()
{
    // Idempotent: safe with no child, a finished child, or a child
    // already killed. abort() (not close()) so the socket is gone
    // before the process is torn down.
    webSocket.abort();
    if (process.state() != QProcess::Running)
        return;
    process.terminate();
    if (!process.waitForFinished(3000)) {
        process.kill();
        process.waitForFinished(3000);
    }
}

bool WebGLTestHelper::reconnect()
{
    webSocket.close();
    return connectToBrowser();
}

bool WebGLTestHelper::connectToBrowser()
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
    if (!connected.wait(5000)) {
        qWarning("WebGLTestHelper::connectToBrowser: cannot connect to port %d", websocketPort);
        return false;
    }
    webSocket.sendTextMessage(connectMessage.toJson());
    return webSocket.state() == QAbstractSocket::ConnectedState;
}

void WebGLTestHelper::sendMouseEvent(Qt::MouseButtons buttons, quint32 x, quint32 y, const int winId)
{
    const QJsonDocument message {
        QJsonObject {
            { QLatin1String("type"), QLatin1String("mouse") },
            { QLatin1String("buttons"), int(buttons) },
            { QLatin1String("layerX"), int(x) },
            { QLatin1String("layerY"), int(y) },
            { QLatin1String("clientX"), int(x) },
            { QLatin1String("clientY"), int(y) },
            // Relative timestamps: epoch ms overflow 32-bit ulong
            // (server uses QString::toULong()).
            { QLatin1String("time"), QString::number(eventClock.elapsed()) },
            { QLatin1String("name"), winId }
        }
    };
    webSocket.sendTextMessage(message.toJson());
}

void WebGLTestHelper::sendMouseClick(quint32 x, quint32 y, int winId)
{
    sendMouseEvent(Qt::LeftButton, x, y, winId);
    sendMouseEvent(Qt::NoButton, x, y, winId);
}

void WebGLTestHelper::sendTextMessage(const QString &message)
{
    webSocket.sendTextMessage(message);
}

int WebGLTestHelper::currentWinId() const
{
    return currentContext ? currentContext->winId : -1;
}

bool WebGLTestHelper::hasTextures() const
{
    return !textures.isEmpty();
}

// Fresh context per (re)connection: id counters restart at 1.
void WebGLTestHelper::resetContextState()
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

bool WebGLTestHelper::findSwapBuffers(const QSignalSpy &spy)
{
    return std::find_if(spy.cbegin(), spy.cend(), [](const QList<QVariant> &list) {
        return list.first() == QLatin1String("swapBuffers");
    }) != spy.cend();
}

void WebGLTestHelper::parseTextMessage(const QString &text)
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

// Split a batched message ([quint32 size][record] each) and parse each
// record. Called inside QTRY_*/QEXPECT_FAIL: use qFail, not QCOMPARE/QVERIFY.
void WebGLTestHelper::parseBinaryMessage(const QByteArray &data)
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

// Parse one record (index, optional response id, parameters, magic).
// Returns false on protocol violation (already reported).
bool WebGLTestHelper::parseGlRecord(const QByteArray &data, QDataStream &stream,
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
            // Blocking: read the response id the server waits for.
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
            // [context id, width, height, winId]; match by winId value
            // (not list index). winId 0 (doneCurrent) clears the context.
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
                // Answer 0, not null (null = not answered yet).
                retval = QJsonValue(0);
        } else if (function == "swapBuffers") {
            lastSwapBuffersId = id;
            if (skipNextSwapBuffers) {
                // Skip the response: server times out after 1000 ms.
                skipNextSwapBuffers = false;
                return true;
            }
            // Value unread (server only waits), so null is safe here.
        } else {
            // Unemulated blocking call: answer non-null 0 (null = not
            // answered yet, would spin until the response timeout).
            qWarning("WebGLTestHelper: unhandled query '%s' (id %d), answering 0",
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
