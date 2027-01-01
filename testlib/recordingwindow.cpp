#include "recordingwindow.h"

#include <QTouchEvent>

bool RecordingWindow::event(QEvent *event)
{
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
}
