#include <QCloseEvent>
#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpressionValidator>
#include <QFileDialog>
#include <QMessageBox>
#include <QTime>
#include <filesystem>


bool ShouldDelete;
std::filesystem::path PathDir;
std::filesystem::path SaveDir;

QStringList normalizeExtensions(const QString &input)
{
    QStringList rawList = input.split(",", Qt::SkipEmptyParts);
    QStringList result;

    for (const QString &ext : rawList) {
        QString trimmed = ext.trimmed();
        if (trimmed.isEmpty()) continue;

        if (!trimmed.startsWith("*")) {
            if (trimmed.startsWith(".")) {
                trimmed = "*" + trimmed;
            } else {
                trimmed = "*." + trimmed;
            }
        }
        result << trimmed;
    }
    return result;
}

QString getUniqueOutputPath(const QString &folder, const QString &baseName, const QString &suffix)
{
    QString path = folder + "/" + baseName + "_out." + suffix;

    int counter = 1;
    while (QFile::exists(path)) {
        path = QString("%1/%2_out_%3.%4").arg(folder, baseName, QString::number(counter), suffix);
        counter++;
    }
    return path;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    QRegularExpressionValidator *validator = new QRegularExpressionValidator(
        QRegularExpression("[0-9A-Fa-f]{1,16}"), this);
    ui->hexval->setValidator(validator);

    ui->onetimeButton->setChecked(true);
    ui->timeEdit->setEnabled(false);
    ui->timeEdit->setDisplayFormat("HH:mm:ss");
    ui->timeEdit->setTime(QTime(0, 0, 5));

    connect(ui->timerButton, &QRadioButton::toggled, this, &MainWindow::on_timerButton_toggled);

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &MainWindow::scanAndQueueFiles);
}

MainWindow::~MainWindow()
{
    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    if (m_worker) {
        m_worker->stop();
    }
    m_pendingFiles.clear();
    delete ui;
    ShouldDelete = false;
    PathDir = ".";
    SaveDir = ".";
}

void MainWindow::on_timerButton_toggled(bool checked)
{
    ui->timeEdit->setEnabled(checked);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    if (m_worker) {
        m_worker->stop();
    }
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(5000);
    }
    event->accept();
}

void MainWindow::on_savebutton_clicked()
{
    QString dirPath = QFileDialog::getExistingDirectory(this, "Directory to save", QString());
    if (!dirPath.isEmpty()) {
        SaveDir = dirPath.toStdString();
        ui->label->setText(dirPath);
    }
}

void MainWindow::on_inputbutton_clicked()
{
    QString dirPath = QFileDialog::getExistingDirectory(this, "Select folder", QString());
    if (!dirPath.isEmpty()) {
        PathDir = dirPath.toStdString();
        ui->label_2->setText(dirPath);
    }
}

void MainWindow::updateFileCounter()
{
    int remaining = m_pendingFiles.size();
    int done = m_totalFiles - remaining - (m_thread ? 1 : 0);
    if (done < 0) done = 0;
    ui->statusbar->showMessage(QString("Processed %1 / %2 files").arg(done).arg(m_totalFiles));
}

void MainWindow::scanAndQueueFiles()
{
    if (m_thread) {
        return;
    }

    QStringList extensionsList = normalizeExtensions(ui->extensions->text());
    QDir dir(QString::fromStdString(PathDir.string()));

    if (!dir.exists()) {
        if (!ui->timerButton->isChecked()) {
            QMessageBox::warning(this, "Error", "Search folder does not exist");
        }
        return;
    }

    QFileInfoList files = dir.entryInfoList(extensionsList, QDir::Files);
    if (files.isEmpty()) {
        if (!ui->timerButton->isChecked()) {
            QMessageBox::information(this, "Info", "No files found");
        }
        return;
    }

    m_pendingFiles.clear();
    for (const QFileInfo &fi : files) {
        m_pendingFiles << fi.absoluteFilePath();
    }

    m_totalFiles = m_pendingFiles.size();
    m_processedCount = 0;
    updateFileCounter();

    processNextFile();
}

void MainWindow::on_startbutton_clicked()
{
    if (m_thread) {
        QMessageBox::information(this, "Info", "Processing already running");
        return;
    }

    QString hexText = ui->hexval->text();
    if (hexText.length() != 16) {
        QMessageBox::warning(this, "Error", "Hex is not consist of 16 symbols");
        return;
    }

    bool ok;
    hexText.toULongLong(&ok, 16);
    if (!ok) {
        QMessageBox::warning(this, "Error", "Wrong hex value");
        return;
    }

    if (ui->timerButton->isChecked()) {
        QTime t = ui->timeEdit->time();
        int intervalMs = (t.hour() * 3600 + t.minute() * 60 + t.second()) * 1000;
        if (intervalMs <= 0) {
            QMessageBox::warning(this, "Error", "Interval must be greater than 0");
            return;
        }
        m_pollTimer->start(intervalMs);
        scanAndQueueFiles();
    } else {
        m_pollTimer->stop();
        scanAndQueueFiles();
    }
}

void MainWindow::processNextFile()
{
    if (m_pendingFiles.isEmpty()) {
        return;
    }

    QString inputPath = m_pendingFiles.takeFirst();
    QFileInfo fileInfo(inputPath);

    QString outputFolder = SaveDir.empty()
                               ? fileInfo.absolutePath()
                               : QString::fromStdString(SaveDir.string());

    QString outputPath = getUniqueOutputPath(outputFolder, fileInfo.baseName(), fileInfo.suffix());

    bool ok;
    quint64 xorKey = ui->hexval->text().toULongLong(&ok, 16);

    m_thread = new QThread;
    m_worker = new Worker;
    m_worker->setup(inputPath, outputPath, xorKey);
    m_worker->moveToThread(m_thread);

    connect(m_thread, &QThread::started, m_worker, &Worker::process);
    connect(m_worker, &Worker::progressChanged, ui->progressBar, &QProgressBar::setValue);
    connect(m_worker, &Worker::finished, this, &MainWindow::onProcessingFinished);
    connect(m_worker, &Worker::finished, m_thread, &QThread::quit);
    connect(m_worker, &Worker::finished, m_worker, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);

    updateFileCounter();
    m_thread->start();
}

void MainWindow::onProcessingFinished(bool success, QString processedPath)
{
    m_thread = nullptr;
    m_worker = nullptr;
    m_isPaused = false;

    if (success) {
        m_processedCount++;
    }

    if (success && ShouldDelete && !processedPath.isEmpty()) {
        std::error_code ec;
        std::filesystem::path path = processedPath.toStdString();
        if (std::filesystem::remove(path, ec)) {
            qDebug() << "deleted file";
        } else {
            qDebug() << "file not found or error:" << QString::fromStdString(ec.message());
        }
    }

    updateFileCounter();

    if (!m_pendingFiles.isEmpty()) {
        processNextFile();
    } else {
        ui->statusbar->showMessage(QString("Done: %1 / %2 files processed").arg(m_processedCount).arg(m_totalFiles), 5000);
    }
}

void MainWindow::on_shoulddel_stateChanged(int arg1)
{
    ShouldDelete = (arg1 != 0);
}

void MainWindow::on_pausebutton_clicked()
{
    if (!m_worker) return;

    if (m_isPaused) {
        m_worker->resume();
        if (ui->timerButton->isChecked()) {
            QTime t = ui->timeEdit->time();
            int intervalMs = (t.hour() * 3600 + t.minute() * 60 + t.second()) * 1000;
            if (intervalMs > 0) {
                m_pollTimer->start(intervalMs);
            }
        }
    } else {
        m_worker->pause();
        m_pollTimer->stop();
    }
    m_isPaused = !m_isPaused;
}

void MainWindow::on_stopbutton_clicked()
{
    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    if (m_worker) {
        m_worker->stop();
    }
    m_pendingFiles.clear();
}