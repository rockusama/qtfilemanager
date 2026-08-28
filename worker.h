#ifndef WORKER_H
#define WORKER_H

#include <QObject>
#include <QString>
#include <atomic>

class Worker : public QObject
{
    Q_OBJECT
public:
    explicit Worker(QObject *parent = nullptr);
    void setup(const QString &inputPath, const QString &outputPath, quint64 xorKey);

public slots:
    void process();
    void pause();
    void resume();
    void stop();

signals:
    void progressChanged(int percent);
    void finished(bool success, QString inputPath);
    void errorOccurred(QString message);

private:
    QString m_inputPath;
    QString m_outputPath;
    quint64 m_xorKey = 0;
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_stopped{false};
};

#endif // WORKER_H