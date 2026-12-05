#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <QButtonGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void startEncoding(const QString &inputPath, const QString &outputPath);

private:
    double getVideoDuration(const QString &ffmpegPath, const QString &inputPath);

    QLineEdit* inputEdit;
    QPushButton* inputBrowseBtn;

    QLineEdit* outputEdit;
    QPushButton* outputBrowseBtn;

    QRadioButton* radio_hevc;
    QRadioButton* radio_av1;
    QButtonGroup* group;

    QPushButton* startButton;
    QPushButton* cancelButton;
    QProgressBar* progressBar;
    QLabel* statusLabel;

    QProcess* m_process = nullptr;
    qint64 m_totalDurationUs = 0;
    bool m_isCancelled = false;

    QElapsedTimer m_timer;
};
#endif // MAINWINDOW_H
