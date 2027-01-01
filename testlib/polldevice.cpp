#include "polldevice.h"

#include <cstring>

void PollDevice::produce(const QByteArray &chunk)
{
    m_data.append(chunk);
    Q_EMIT readyRead();
}

QByteArray PollDevice::unread() const
{
    return m_data;
}

qint64 PollDevice::bytesAvailable() const
{
    return m_data.size();
}

qint64 PollDevice::readData(char *data, qint64 maxSize)
{
    const auto count = qMin<qint64>(maxSize, m_data.size());
    if (count > 0) {
        std::memcpy(data, m_data.constData(), count);
        m_data.remove(0, count);
    }
    return count;
}

qint64 PollDevice::writeData(const char *, qint64)
{
    return -1;
}

bool PollDevice::isSequential() const
{
    return true;
}
