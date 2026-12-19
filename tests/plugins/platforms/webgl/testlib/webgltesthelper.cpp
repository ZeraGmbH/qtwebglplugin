#include "webgltesthelper.h"

#include "parameters.h"

#include <QtCore/qdebug.h>
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlibraryinfo.h>
#include <QtCore/qregularexpression.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtTest/qtest.h>

#include <algorithm>
#include <limits>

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

WebGLTestHelper::WebGLTestHelper(QObject *parent) :
    QObject(parent)
{
    connect(&webSocket, &QWebSocket::binaryMessageReceived,
            this, &WebGLTestHelper::parseBinaryMessage);
    connect(&webSocket, &QWebSocket::textMessageReceived,
            this, &WebGLTestHelper::parseTextMessage);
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
    // Make the webgl platform plugin discoverable by the qmlscene child
    // process: the plugin is built into <build>/plugins, four levels above
    // this helper's build directory. An explicitly provided QT_PLUGIN_PATH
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
    environment << QStringLiteral("QT_QPA_PLATFORM=webgl:port=") + QString::number(port);
    process.setEnvironment(environment);
    process.start();
    process.waitForStarted();
    if (!process.isOpen()) {
        qWarning("WebGLTestHelper::start: cannot start %s: %s",
                 qPrintable(process.program()), qPrintable(process.errorString()));
        return false;
    }
#if defined(QT_DEBUG)
    connect(&process, &QProcess::readyReadStandardOutput, [=]() {
        while (process.bytesAvailable())
            qDebug() << process.pid() << process.readLine();
    });
#endif // defined(QT_DEBUG)

    // qmlscene needs some time to start up before it opens the port, and a
    // connection attempt fails fast (connection refused) while nothing is
    // listening yet - so keep retrying for up to 5 seconds, like the
    // original QTRY_VERIFY(tryToConnect()) did.
    QElapsedTimer startupWait;
    startupWait.start();
    while (!tryToConnect(port)) {
        if (!process.isOpen() || startupWait.elapsed() > 5000) {
            qWarning("WebGLTestHelper::start: the application did not open port %d", port);
            return false;
        }
        QTest::qWait(50);
    }

    // The served webqt.js tells the browser which websocket port to use.
    auto reply = manager.get(QNetworkRequest(QUrl(QString("http://localhost:%1/webqt.js").arg(port))));
    QSignalSpy replyFinishedSpy(reply, &QNetworkReply::finished);
    if (!replyFinishedSpy.wait(5000)) {
        qWarning("WebGLTestHelper::start: no answer from the HTTP server on port %d", port);
        return false;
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
        return false;
    }
    websocketPort = match.captured(1).toInt();

    return connectToBrowser();
}

void WebGLTestHelper::stop()
{
    webSocket.close();
    process.kill();
    process.waitForFinished();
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

// The server creates a fresh context for every (re)connection: its object id
// counters restart at 1, so the id -> index mapping built from the
// server-allocated ids has to start over.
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
        // Our connect message changed the scene's size, forcing a swapBuffers() call.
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

// The server batches GL commands: one websocket message contains a sequence
// of length-prefixed records [quint32 recordSize][record], so that a frame's
// commands reach the client in one burst. Split them up and parse each one.
// This function gets called inside a QTRY_* that is subject to
// a QEXPECT_FAIL, which treats QCOMPARE and QVERIFY specially, so we have to
// avoid using those.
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

// Parses one record of a (possibly batched) message: function index,
// optional response id, parameters and the end-of-record magic. Returns
// false on protocol violations, which have been reported already.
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
