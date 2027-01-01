#ifndef POLLDEVICE_H
#define POLLDEVICE_H

#include <QByteArray>
#include <QIODevice>

// Stream-like device: produced data is available until drained.
// (QBuffer cannot model this: bytesAvailable() is size - position.)
class PollDevice : public QIODevice
{
    Q_OBJECT
public:
    void produce(const QByteArray &chunk);

    QByteArray unread() const;

    // Server polls this for new data.
    qint64 bytesAvailable() const override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 maxSize) override;
    bool isSequential() const override;

private:
    QByteArray m_data;
};

#endif // POLLDEVICE_H
