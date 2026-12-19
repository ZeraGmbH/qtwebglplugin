#ifndef TEST_WEBGL_H
#define TEST_WEBGL_H

#include "webgltesthelper.h"

#include <QtTest/qtest.h>
#include <QtNetwork/qnetworkaccessmanager.h>

class test_webgl : public QObject
{
    Q_OBJECT

private slots:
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

private:
    WebGLTestHelper helper;
    QNetworkAccessManager manager;
};
#endif // TEST_WEBGL_H