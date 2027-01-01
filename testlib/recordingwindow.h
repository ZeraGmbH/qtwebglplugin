#ifndef RECORDINGWINDOW_H
#define RECORDINGWINDOW_H

#include <QEvent>
#include <QList>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVector>
#include <QWindow>

// Records the QTouchEvent(s) QWindowSystemInterface delivers to a window.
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

    bool event(QEvent *event) override;

    void clearRecords();

    QList<EventRecord> records;
};

#endif // RECORDINGWINDOW_H
