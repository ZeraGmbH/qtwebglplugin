/****************************************************************************
**
** Copyright (C) 2026 The Qt Company Ltd.
** Contact: https://www.qt.io/licensing/
**
** This file is part of the Qt WebGL module of the Qt Toolkit.
**
** GNU General Public License Usage
** Permission is hereby granted, free of charge, to any person obtaining
** a copy of the Qt WebGL plugin and associated documentation files (the
** "Software"), to deal in the Software without restriction, including
** without limitation the rights to use, copy, modify, merge, publish,
** distribute, sublicense, and/or sell copies of the Software, and to
** permit persons to whom the Software is furnished to do so, subject to
** the following conditions:
**
** The above copyright notice and this permission notice shall be
** included in all copies or substantial portions of the Software.
**
** THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
** EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
** MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
** NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
** LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
** OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
** WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**
****************************************************************************/

#ifndef TEST_HTTPSERVER_H
#define TEST_HTTPSERVER_H

#include <QTest>

// Unit test for QWebGLHttpServer's custom-request-device polling: the
// server must push newly produced device data to a connected client, and
// must stop polling (and not touch the device) once that client
// disconnects. Runs standalone with QCoreApplication, without the webgl
// platform plugin being loaded.
class test_httpserver : public QObject
{
    Q_OBJECT
private slots:
    void customDevicePollingStopsOnDisconnect();
};

#endif // TEST_HTTPSERVER_H
