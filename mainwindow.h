#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <QButtonGroup>
#include <QCloseEvent>
#include <QComboBox>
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
#include <QSet>
#include <QSettings>
#include <QThread>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void startEncoding(const QString &inputPath, const QString &outputPath);
    void updateAccelCombo();

private:
    QString findFfmpegPath() const;
    QString configFilePath() const;
    void setInputFile(const QString &filePath, bool overwriteOutput = true);
    void setEncodingUiState(bool isEncoding);
    double getVideoDuration(const QString &ffmpegPath, const QString &inputPath);
    void detectSupportedEncoders(bool forceRefresh = false);
    static bool testEncoder(const QString &ffmpegPath, const QString &encoderName);

    QLineEdit* inputEdit;
    QPushButton* inputBrowseBtn;

    QLineEdit* outputEdit;
    QPushButton* outputBrowseBtn;

    QRadioButton* radio_hevc;
    QRadioButton* radio_av1;
    QButtonGroup* group;
    QComboBox* accelCombo;
    QPushButton* refreshAccelBtn;

    QPushButton* startButton;
    QPushButton* cancelButton;
    QProgressBar* progressBar;
    QLabel* statusLabel;

    QProcess* m_process = nullptr;
    qint64 m_totalDurationUs = 0;
    bool m_isCancelled = false;
    QElapsedTimer m_timer;
    QString m_lastErrorLog;
    QString m_currentOutputPath;

    QSet<QString> m_supportedEncoders;
    QThread* m_detectThread = nullptr;
    bool m_isDetecting = false;
};
#endif // MAINWINDOW_H
