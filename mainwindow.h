#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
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

private slots:
    void startEncoding(const QString &inputPath, const QString &outputPath);

private:
    QLineEdit* inputEdit;
    QPushButton* inputBrowseBtn;

    QLineEdit* outputEdit;
    QPushButton* outputBrowseBtn;

    QRadioButton* radio_hevc;
    QRadioButton* radio_av1;
    QButtonGroup* group;

    QPushButton* startButton;
    QProgressBar* progressBar;

    QProcess* m_process = nullptr;
    qint64 m_totalDurationUs = 0;
};
#endif // MAINWINDOW_H
