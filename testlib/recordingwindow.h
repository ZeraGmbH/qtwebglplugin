#ifndef RECORDINGWINDOW_H
#define RECORDINGWINDOW_H

#include <QEvent>
#include <QList>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVector>
#include <QWindow>

// Records the QTouchEvent(s) and QWheelEvent(s) QWindowSystemInterface
// delivers to a window.
class RecordingWindow : public QWindow
{
public:
    struct TouchPointRecord
    {
        int id = -1;
        Qt::TouchPointState state = Qt::TouchPointStationary;
        qreal pressure = 0;
        QPointF normalizedPos;
        QSizeF ellipseDiameters;
        QPointF screenPos;
        QVector<QPointF> rawScreenPositions;
    };

    struct EventRecord
    {
        QEvent::Type type = QEvent::None;
        QString deviceName;
        QList<TouchPointRecord> touchPoints;
    };

    struct WheelRecord
    {
        // Non-deprecated Qt 5.15 accessors only: pos()/globalPos() and
        // orientation() are deprecated in favour of position()/
        // globalPosition() and the angleDelta()/pixelDelta() components.
        QPointF position;
        QPointF globalPosition;
        QPoint pixelDelta;
        QPoint angleDelta;
        Qt::ScrollPhase phase = Qt::NoScrollPhase;
    };

    bool event(QEvent *event) override;

    void clearRecords();

    QList<EventRecord> records;
    QList<WheelRecord> wheelRecords;
};

#endif // RECORDINGWINDOW_H
