#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "worker.h"
#include <QMainWindow>
#include <QThread>
#include <QStringList>
#include <QTimer>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    Ui::MainWindow *ui;
    QThread *m_thread = nullptr;
    Worker *m_worker = nullptr;
    bool m_isPaused = false;
    QStringList m_pendingFiles;

    QTimer *m_pollTimer = nullptr;
    int m_totalFiles = 0;
    int m_processedCount = 0;

    void processNextFile();
    void scanAndQueueFiles();
    void updateFileCounter();

private slots:
    void on_savebutton_clicked();
    void on_startbutton_clicked();
    void on_shoulddel_stateChanged(int arg1);
    void onProcessingFinished(bool success, QString processedPath);
    void on_inputbutton_clicked();
    void on_pausebutton_clicked();
    void on_stopbutton_clicked();
    void on_timerButton_toggled(bool checked);
};

#endif // MAINWINDOW_H