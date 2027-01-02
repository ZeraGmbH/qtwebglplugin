#include "recordingwindow.h"

#include <QMouseEvent>
#include <QTouchEvent>
#include <QWheelEvent>

bool RecordingWindow::event(QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease
        || event->type() == QEvent::MouseButtonDblClick || event->type() == QEvent::MouseMove) {
        const auto *mouseEvent = static_cast<const QMouseEvent *>(event);
        MouseRecord record;
        record.type = event->type();
        record.localPos = mouseEvent->localPos();
        record.screenPos = mouseEvent->screenPos();
        record.button = mouseEvent->button();
        record.buttons = mouseEvent->buttons();
        record.modifiers = mouseEvent->modifiers();
        record.timestamp = mouseEvent->timestamp();
        mouseRecords.append(record);
        return true;
    }
    if (event->type() == QEvent::Wheel) {
        const auto *wheelEvent = static_cast<const QWheelEvent *>(event);
        WheelRecord record;
        record.position = wheelEvent->position();
        record.globalPosition = wheelEvent->globalPosition();
        record.pixelDelta = wheelEvent->pixelDelta();
        record.angleDelta = wheelEvent->angleDelta();
        record.phase = wheelEvent->phase();
        wheelRecords.append(record);
        return true;
    }
    if (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate
        || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel) {
        const auto *touchEvent = static_cast<const QTouchEvent *>(event);
        EventRecord record;
        record.type = event->type();
        if (touchEvent->device())
            record.deviceName = touchEvent->device()->name();
        for (const auto &point : touchEvent->touchPoints()) {
            TouchPointRecord pointRecord;
            pointRecord.id = point.id();
            pointRecord.state = point.state();
            pointRecord.pressure = point.pressure();
            pointRecord.normalizedPos = point.normalizedPos();
            pointRecord.ellipseDiameters = point.ellipseDiameters();
            pointRecord.screenPos = point.screenPos();
            pointRecord.rawScreenPositions = point.rawScreenPositions();
            record.touchPoints.append(pointRecord);
        }
        records.append(record);
        return true;
    }
    return QWindow::event(event);
}

void RecordingWindow::clearRecords()
{
    records.clear();
    wheelRecords.clear();
    mouseRecords.clear();
}
