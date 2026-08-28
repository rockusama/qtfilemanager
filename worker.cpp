#include "worker.h"
#include <QFile>
#include <QThread>

Worker::Worker(QObject *parent) : QObject(parent)
{
}

void Worker::setup(const QString &inputPath, const QString &outputPath, quint64 xorKey)
{
    m_inputPath = inputPath;
    m_outputPath = outputPath;
    m_xorKey = xorKey;
}

void Worker::process()
{
    QFile inFile(m_inputPath);
    if (!inFile.open(QIODevice::ReadOnly)) {
        emit errorOccurred("error opening file");
        emit finished(false, m_inputPath);
        return;
    }

    QFile outFile(m_outputPath);
    if (!outFile.open(QIODevice::WriteOnly)) {
        emit errorOccurred("error outputting");
        emit finished(false, m_inputPath);
        return;
    }

    const qint64 totalSize = inFile.size();
    const qint64 chunkSize = 1024 * 1024; // 1MB
    QByteArray keyBytes(reinterpret_cast<const char*>(&m_xorKey), sizeof(m_xorKey));
    qint64 bytesProcessed = 0;

    while (!inFile.atEnd()) {
        if (m_stopped) {
            inFile.close();
            outFile.close();
            emit finished(false, m_inputPath);
            return;
        }

        while (m_paused && !m_stopped) {
            QThread::msleep(100);
        }

        if (m_stopped) {
            inFile.close();
            outFile.close();
            emit finished(false, m_inputPath);
            return;
        }

        QByteArray chunk = inFile.read(chunkSize);
        for (int i = 0; i < chunk.size(); ++i) {
            chunk[i] = chunk[i] ^ keyBytes[(bytesProcessed + i) % 8];
        }
        outFile.write(chunk);

        bytesProcessed += chunk.size();
        int percent = totalSize > 0 ? static_cast<int>((bytesProcessed * 100) / totalSize) : 100;
        emit progressChanged(percent);
    }

    inFile.close();
    outFile.close();
    emit finished(true, m_inputPath);
}

void Worker::pause() { m_paused = true; }
void Worker::resume() { m_paused = false; }
void Worker::stop() { m_stopped = true; }